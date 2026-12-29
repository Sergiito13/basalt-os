#include "input.hpp"

#include <array>
#include <cstdio>
#include <cstdint>
#include <string_view>
#include <utility>

#ifdef _WIN32
#include "windows_input.hpp"
#endif

namespace {
using namespace basalt;
using namespace basalt::device;
using K = LockKey;
using S = LockScreen;
unsigned scenario = 0, index = 0;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "scenario=%u case=%u line=%d: %s\n", scenario, index, __LINE__, #x); return false; } } while(false)

unsigned raw_for(int i) {
    for (unsigned raw = 1; raw <= 68; ++raw)
        if (position(raw) == i) return raw;
    return 0;
}
constexpr unsigned pressed(unsigned raw) { return raw | 128u; }

struct Event {
    bool character = false;
    unsigned value = 0;
    bool operator==(Event rhs) const { return character == rhs.character && value == rhs.value; }
};
struct Sink {
    S current = S::menu;
    bool accept = true, change_screen = false, overflow = false;
    unsigned count = 0;
    std::array<Event,16> events{};
    S screen() const noexcept { return current; }
    void add(Event event) {
        if (count < events.size()) events[count++] = event;
        else overflow = true;
    }
    bool press(K key) {
        add({false,static_cast<unsigned>(key)});
        if (change_screen) current=S::files;
        return accept;
    }
    bool type(char16_t ch) { add({true,static_cast<unsigned>(ch)}); return accept; }
    bool matches(K key) const { return count && events[count-1] == Event{false,static_cast<unsigned>(key)}; }
};

// A register-level deterministic FIFO snapshot. No I2C bus, hardware or
// timing guesses; inject a read failure at any of the protocol stages.
struct Bus {
    unsigned initial = 1, final_status = 1, count = 0;
    std::array<unsigned,10> events{};
    unsigned read_calls = 0, status_reads = 0, event_reads = 0;
    unsigned fail_read = 99, ack_calls = 0, ack_value = 0;
    bool ack_ok = true, unexpected_register = false;
    bool read(unsigned reg,std::uint8_t &out) {
        if (read_calls++ == fail_read) return false;
        if (reg == 2) out=static_cast<std::uint8_t>(status_reads++ == 0 ? initial : final_status);
        else if (reg == 3) out=static_cast<std::uint8_t>(count);
        else if (reg == 4 && event_reads < events.size()) out=static_cast<std::uint8_t>(events[event_reads++]);
        else { unexpected_register=true; return false; }
        return true;
    }
    bool write(unsigned reg,unsigned value) {
        ++ack_calls; ack_value=value;
        if(reg != 2) unexpected_register=true;
        return ack_ok && reg == 2;
    }
};
template<class SinkType>
Poll idle(Keyboard &key,SinkType &sink,std::uint32_t time,KeyRepeatMode mode=KeyRepeatMode::normal) {
    Bus bus;
    bus.initial=bus.final_status=0;
    return drain(bus,key,sink,time,nullptr,0,mode);
}
template<class SinkType>
bool tap(Keyboard &key,SinkType &sink,unsigned raw) {
    const bool changed=key.apply(pressed(raw),sink);
    key.apply(raw,sink);
    return changed;
}

bool rollover() {
    scenario=1;
    // The existing mapping test proves all 56 positions are unique. Exclude
    // Fn, Shift and the three blocked modifiers: 51 ordinary physical keys.
    std::array<int,51> plain{};
    unsigned n=0;
    std::array<Event,56> expected{};
    for(int i=0;i<56;++i) {
        if(i==28 || i==29 || i==42 || i==43 || i==44) continue;
        CHECK(n<plain.size()&&raw_for(i));
        plain[n++]=i;
        Sink sink; Keyboard keyboard;
        CHECK(tap(keyboard,sink,raw_for(i))&&sink.count==1&&!sink.overflow);
        expected[i]=sink.events[0]; // Isolated mapping as an oracle for simultaneous replay.
        CHECK(idle(keyboard,sink,10000)==Poll::idle&&sink.count==1);
    }
    CHECK(n==plain.size());
    unsigned traces=0;
    for(int first : plain) for(int second : plain) {
        if(first==second) continue;
        for(bool reverse_release : {false,true}) for(bool split : {false,true}) {
            ++index;
            Keyboard keyboard; Sink sink;
            const auto a=raw_for(first), b=raw_for(second);
            // Orphan release, two downs, duplicated downs, and both release orders.
            const std::array<unsigned,7> sequence{a,pressed(a),pressed(b),pressed(a),
                pressed(b),reverse_release?b:a,reverse_release?a:b};
            if(split) {
                for(unsigned raw : sequence) {
                    Bus bus; bus.count=1; bus.events[0]=raw;
                    const auto result=drain(bus,keyboard,sink,17);
                    CHECK(result==Poll::idle||result==Poll::changed);
                    CHECK(bus.event_reads==1&&bus.ack_calls==1&&bus.ack_value==1);
                }
            } else {
                Bus bus; bus.count=static_cast<unsigned>(sequence.size());
                for(unsigned i=0;i<bus.count;++i) bus.events[i]=sequence[i];
                CHECK(drain(bus,keyboard,sink,17)==Poll::changed);
                CHECK(bus.event_reads==bus.count&&bus.ack_calls==1&&!bus.unexpected_register);
            }
            CHECK(sink.count==2&&!sink.overflow);
            CHECK(sink.events[0]==expected[first]&&sink.events[1]==expected[second]);
            CHECK(idle(keyboard,sink,20000)==Poll::idle&&sink.count==2);
            // A new press after release must be accepted, even when it follows duplicates.
            CHECK(tap(keyboard,sink,a)&&sink.count==3&&sink.events[2]==expected[first]);
            ++traces;
        }
    }
    CHECK(traces==10200);
    // Capacity boundary: a complete valid snapshot of ten events, with five keys
    // held simultaneously and released in a different order.
    Keyboard keyboard; Sink sink;
    Bus full; full.count=10;
    for(unsigned i=0;i<5;++i) {
        full.events[i]=pressed(raw_for(plain[i]));
        full.events[i+5]=raw_for(plain[4-i]);
    }
    CHECK(drain(full,keyboard,sink,17)==Poll::changed&&sink.count==5&&full.event_reads==10);
    for(unsigned i=0;i<5;++i) CHECK(sink.events[i]==expected[plain[i]]);
    CHECK(idle(keyboard,sink,500)==Poll::idle);
    // A real down/up/down sequence is a second tap, not an electrical bounce
    // that the software can infer. Test the distinction rather than invent a
    // debounce delay. A missing release without a loss flag still suppresses duplicates.
    const auto letter=raw_for(15);
    CHECK(tap(keyboard,sink,letter)&&keyboard.apply(pressed(letter),sink)&&sink.count==7);
    CHECK(!keyboard.apply(pressed(letter),sink)&&sink.count==7);
    keyboard.apply(letter,sink);
    CHECK(tap(keyboard,sink,letter)&&sink.count==8);
    std::printf("Rollover: %u traces, 51 ordinary keys; no duplicate dispatch, no phantom repeat.\n",traces);
    return true;
}

bool modifiers() {
    scenario=2;
    const auto fn=raw_for(28);
    unsigned traces=0;
    // Exact Ctrl-equivalent shortcuts Fn+8 and Fn+9. A third held key
    // must not accidentally invoke them, regardless of press/release order.
    for(S screen : {S::menu,S::terminal,S::editor}) {
        for(int target : {8,9}) {
            const auto raw=raw_for(target);
            const auto action=target==8?K::sessions:K::quick_lock;
            for(bool fn_first : {false,true}) for(bool release_fn_first : {false,true}) {
                Keyboard keyboard; Sink sink; sink.current=screen;
                keyboard.apply(pressed(fn_first?fn:raw),sink);
                keyboard.apply(pressed(fn_first?raw:fn),sink);
                CHECK(sink.count==1);
                if(fn_first) CHECK(sink.matches(action));
                else CHECK(sink.events[0]==(Event{true,static_cast<unsigned>('0'+target)}));
                // Duplicated downs or merely releasing Fn cannot cause another action.
                keyboard.apply(pressed(raw),sink);
                keyboard.apply(pressed(fn),sink);
                keyboard.apply(release_fn_first?fn:raw,sink);
                keyboard.apply(release_fn_first?raw:fn,sink);
                CHECK(idle(keyboard,sink,10000)==Poll::idle&&sink.count==1);
                CHECK(tap(keyboard,sink,raw)&&sink.events[1]==(Event{true,static_cast<unsigned>('0'+target)}));
                ++index; ++traces;
            }
            for(int third=0;third<56;++third) {
                if(third==28||third==target) continue;
                for(bool fn_first : {false,true}) {
                    Keyboard keyboard; Sink sink; sink.current=screen;
                    const auto other=raw_for(third);
                    keyboard.apply(pressed(fn_first?fn:other),sink);
                    keyboard.apply(pressed(fn_first?other:fn),sink);
                    const auto before=sink.count;
                    CHECK(!keyboard.apply(pressed(raw),sink)&&sink.count==before);
                    keyboard.apply(other,sink);
                    CHECK(!keyboard.apply(pressed(raw),sink)&&sink.count==before);
                    keyboard.apply(raw,sink);
                    keyboard.apply(fn,sink);
                    CHECK(idle(keyboard,sink,10000)==Poll::idle&&sink.count==before);
                    CHECK(tap(keyboard,sink,raw)&&sink.count==before+1);
                    ++index; ++traces;
                }
            }
        }
    }
    CHECK(traces==672);
    // Shift rollover: a held Q is not retroactively capitalized. Releasing
    // Shift before Q allows the following press to be lower-case again.
    const auto shift=raw_for(29), q=raw_for(15);
    Keyboard keyboard; Sink sink;
    CHECK(keyboard.apply(pressed(q),sink)&&sink.events[0]==(Event{true,'q'}));
    CHECK(!keyboard.apply(pressed(shift),sink));
    CHECK(!keyboard.apply(pressed(q),sink)&&sink.count==1);
    keyboard.apply(q,sink);
    CHECK(tap(keyboard,sink,q)&&sink.events[1]==(Event{true,'Q'}));
    keyboard.apply(shift,sink);
    CHECK(tap(keyboard,sink,q)&&sink.events[2]==(Event{true,'q'}));
    std::printf("Fn: %u chord-order traces incl. all 54 third-key positions; Shift ordering verified.\n",traces);
    return true;
}

bool repeats() {
    scenario=3;
    unsigned traces=0;
    const std::array<int,6> repeatable{4,5,39,52,53,54};
    const std::array<K,6> actions{K::output_older,K::output_newer,K::up,K::left,K::down,K::right};
    const auto fn=raw_for(28);
    for(S screen : {S::menu,S::terminal,S::editor,S::keyboard_test}) {
        for(auto mode : {KeyRepeatMode::normal,KeyRepeatMode::fast,KeyRepeatMode::disabled}) {
            for(unsigned k=0;k<repeatable.size();++k) for(std::uint32_t start : {0u,0xffffff80u}) {
                ++index; ++traces;
                Keyboard keyboard; Sink sink; sink.current=screen;
                const auto raw=raw_for(repeatable[k]);
                keyboard.apply(pressed(fn),sink,start,nullptr,0,mode);
                CHECK(keyboard.apply(pressed(raw),sink,start,nullptr,0,mode)&&sink.count==1&&sink.matches(actions[k]));
                if(mode==KeyRepeatMode::disabled||screen==S::keyboard_test) {
                    CHECK(idle(keyboard,sink,start+10000,mode)==Poll::idle&&sink.count==1);
                    continue;
                }
                const unsigned delay=mode==KeyRepeatMode::normal?400:260;
                const unsigned interval=mode==KeyRepeatMode::normal?100:55;
                CHECK(idle(keyboard,sink,start+delay-1,mode)==Poll::idle&&sink.count==1);
                // A duplicate held event does not dispatch or reset the repeat timer.
                CHECK(!keyboard.apply(pressed(raw),sink,start+delay-1,nullptr,0,mode));
                CHECK(idle(keyboard,sink,start+delay,mode)==Poll::changed&&sink.count==2&&sink.matches(actions[k]));
                CHECK(idle(keyboard,sink,start+delay+interval-1,mode)==Poll::idle);
                CHECK(idle(keyboard,sink,start+delay+interval,mode)==Poll::changed&&sink.count==3);
                CHECK(idle(keyboard,sink,start+10000,mode)==Poll::changed&&sink.count==4);
                CHECK(idle(keyboard,sink,start+10000,mode)==Poll::idle&&sink.count==4); // no catch-up burst
                // Orphan release did not terminate the active chord.
                keyboard.apply(raw_for(15),sink,start+10001,nullptr,0,mode);
                CHECK(idle(keyboard,sink,start+10000+interval,mode)==Poll::changed&&sink.count==5);
                // Real Fn release must terminate repetition; re-pressing Fn while arrow
                // remains held does not resurrect it.
                keyboard.apply(fn,sink,start+10200,nullptr,0,mode);
                keyboard.apply(pressed(fn),sink,start+10201,nullptr,0,mode);
                CHECK(idle(keyboard,sink,start+20000,mode)==Poll::idle&&sink.count==5);
                keyboard.apply(raw,sink);
                keyboard.apply(fn,sink);
            }
        }
    }
    CHECK(traces==144);
    // Change the destination screen while handling a repeated key; the
    // original hold must stop immediately, not navigate the new screen.
    Keyboard keyboard; Sink sink;
    keyboard.apply(pressed(fn),sink);
    CHECK(keyboard.apply(pressed(raw_for(39)),sink));
    sink.change_screen=true;
    CHECK(keyboard.repeat(400,sink)&&sink.current==S::files&&sink.count==2);
    CHECK(!keyboard.repeat(500,sink)&&sink.count==2);
    std::printf("Repeat: %u timing traces, normal 400/100 ms, fast 260/55 ms, disabled and test screen, uint32 wrap.\n",traces);
    return true;
}

bool rejected_batch(Bus &bus,Poll expected) {
    Keyboard keyboard; Sink sink;
    const auto fn=raw_for(28), arrow=raw_for(39);
    keyboard.apply(pressed(fn),sink);
    CHECK(keyboard.apply(pressed(arrow),sink)&&sink.count==1);
    CHECK(drain(bus,keyboard,sink,500)==expected);
    CHECK(!bus.unexpected_register&&sink.count==1&&!sink.overflow);
    CHECK(idle(keyboard,sink,10000)==Poll::idle&&sink.count==1);
    CHECK(tap(keyboard,sink,raw_for(15))&&sink.count==2&&sink.events[1]==(Event{true,'q'}));
    // New chord can be recognized after fault/overflow; no stale held state.
    keyboard.apply(pressed(fn),sink);
    CHECK(tap(keyboard,sink,raw_for(8))&&sink.count==3&&sink.matches(K::sessions));
    return true;
}

bool fifo_faults() {
    scenario=4;
    unsigned traces=0;
    for(unsigned count=0;count<=10;++count) {
        // Initial status/count, every event read, final status, acknowledgment.
        for(unsigned fail=0;fail<count+3;++fail) {
            Bus bus; bus.count=count; bus.fail_read=fail;
            bus.events.fill(pressed(raw_for(15)));
            CHECK(rejected_batch(bus,Poll::fault)&&bus.ack_calls==0);
            ++index; ++traces;
        }
        Bus ack; ack.count=count; ack.events.fill(pressed(raw_for(15))); ack.ack_ok=false;
        CHECK(rejected_batch(ack,Poll::fault)&&ack.event_reads==count&&ack.ack_calls==1);
        ++index; ++traces;
        for(unsigned slot=0;slot<count;++slot) {
            Bus bus; bus.count=count; bus.events.fill(pressed(raw_for(15))); bus.events[slot]=128; // invalid key code
            CHECK(rejected_batch(bus,Poll::lost)&&bus.event_reads==count&&bus.ack_calls==1);
            ++index; ++traces;
        }
        for(bool late : {false,true}) {
            Bus bus; bus.count=count; bus.events.fill(pressed(raw_for(15)));
            if(late) bus.final_status=9; else bus.initial=9;
            CHECK(rejected_batch(bus,Poll::lost)&&bus.event_reads==count&&bus.ack_calls==1);
            CHECK(bus.ack_value==(late?9u:1u));
            ++index; ++traces;
        }
        // Reserved status bits are protocol faults at either sampling point.
        for(bool late : {false,true}) {
            Bus bus; bus.count=count; bus.events.fill(pressed(raw_for(15)));
            if(late) bus.final_status=4; else bus.initial=4;
            CHECK(rejected_batch(bus,Poll::fault)&&bus.ack_calls==0);
            CHECK(bus.event_reads==(late?count:0));
            ++index; ++traces;
        }
    }
    for(unsigned count=11;count<=255;++count) {
        Bus bus; bus.count=count;
        CHECK(rejected_batch(bus,Poll::fault)&&bus.event_reads==0&&bus.ack_calls==0);
        ++index; ++traces;
    }
    // Overflow plus an I/O failure: fault takes priority and still discards all events.
    Bus both; both.count=2; both.initial=9; both.fail_read=3;
    both.events.fill(pressed(raw_for(15)));
    CHECK(rejected_batch(both,Poll::fault));
    ++traces;
    CHECK(traces==444);
    std::printf("FIFO: %u injected faults/losses; atomic rejection, no partial action, no stale modifier/hold, fresh input restored.\n",traces);
    return true;
}

struct Settings final : SettingsStore {
    unsigned writes=0;
    Read read(Record &out) noexcept override {
        SettingsValues value{};
        value.quick_lock=true;
        value.unlock_destination=UnlockDestination::terminal;
        out=encode(value); return Read::ready;
    }
    bool write(const Record &) noexcept override { ++writes; return false; }
};
bool real_session() {
    scenario=5;
    LockFlow flow([](const void *,std::u16string_view pin) noexcept{return pin==u"qa";},nullptr,Card{false},true);
    Settings settings;
    flow.load_settings(settings);
    Keyboard keyboard;
    const auto fn=raw_for(28), q=raw_for(15), a=raw_for(30), enter=raw_for(41);
    // Both character keys in the same FIFO batch, with held duplicates.
    Bus pin; pin.count=7; pin.events={pressed(q),pressed(a),pressed(q),pressed(a),a,q,pressed(enter)};
    CHECK(drain(pin,keyboard,flow)==Poll::changed&&flow.screen()==S::terminal);
    keyboard.apply(enter,flow);
    CHECK(tap(keyboard,flow,q)&&std::string_view(flow.shell().input())=="q");
    keyboard.apply(pressed(fn),flow);
    CHECK(tap(keyboard,flow,raw_for(8))&&flow.screen()==S::sessions);
    CHECK(tap(keyboard,flow,raw_for(8))&&flow.screen()==S::terminal);
    CHECK(keyboard.apply(pressed(raw_for(9)),flow)&&flow.screen()==S::lock);
    // The lock chord sets a wake barrier until every held key is released.
    CHECK(!keyboard.apply(pressed(q),flow)&&flow.password_length()==0);
    keyboard.apply(raw_for(9),flow);
    keyboard.apply(fn,flow);
    CHECK(!keyboard.apply(pressed(a),flow)&&flow.password_length()==0);
    keyboard.apply(q,flow);
    keyboard.apply(a,flow);
    CHECK(tap(keyboard,flow,q)&&tap(keyboard,flow,a)&&tap(keyboard,flow,enter));
    CHECK(flow.screen()==S::terminal&&std::string_view(flow.shell().input())=="q"&&!settings.writes);
    std::puts("Real LockFlow: atomic multi-key PIN, exact sessions/quick-lock and swallowed held keys before reauth.");
    return true;
}

#ifdef _WIN32
bool preview_mapping() {
    using namespace basalt::preview;
    scenario=6;
    unsigned checked=0;
    // The adapter's pure translator is the actual Win32 key mapping. Focus,
    // message-repeat suppression and AltGr handling live in the window loop;
    // those require interactive validation, not an electrical fixture.
    for(unsigned code=0;code<=255;++code) for(unsigned mask=0;mask<8;++mask) {
        const auto action=session_key(code,mask);
        CHECK(action.has_value()==(code==VK_F8&&mask==0));
        if(action) CHECK(*action==K::sessions);
        ++checked;
    }
    const std::array<std::pair<WPARAM,K>,6> pairs{{{VK_UP,K::up},{VK_DOWN,K::down},
        {VK_LEFT,K::left},{VK_RIGHT,K::right},{VK_PRIOR,K::output_older},{VK_NEXT,K::output_newer}}};
    for(auto entry:pairs) CHECK(lock_key(entry.first,false)==entry.second);
    CHECK(editor_key(VK_LEFT,false,true)==K::select_left&&editor_key(VK_RIGHT,false,true)==K::select_right);
    CHECK(editor_key(VK_UP,false,true)==K::select_up&&editor_key(VK_DOWN,false,true)==K::select_down);
    std::printf("Windows translation: %u session shortcut combinations and direction parity.\n",checked);
    return true;
}
#endif
} // namespace

int main(int argc,char **argv) {
    if(argc!=2) return 2;
    const std::string_view test(argv[1]);
    if(test=="rollover") return rollover()?0:1;
    if(test=="modifiers") return modifiers()?0:1;
    if(test=="repeat") return repeats()?0:1;
    if(test=="fifo") return fifo_faults()?0:1;
    if(test=="session") return real_session()?0:1;
#ifdef _WIN32
    if(test=="windows") return preview_mapping()?0:1;
#endif
    return 2;
}
