#include "basalt/last_good_settings.hpp"
#include "basalt/lock_flow.hpp"
#include "preview_power.hpp"

#include <array>
#include <cstdio>
#include <string_view>

namespace {
using namespace basalt;
using namespace basalt::preview;
using K = LockKey;
using S = LockScreen;
using Record = SettingsStore::Record;
unsigned scenario = 0, index = 0;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "scenario=%u replay=%u line=%d: %s\n",scenario,index,__LINE__,#x); return false; } } while(false)

enum class Cut { none, before, after, lost_reply };
struct Plan {
    Cut mode = Cut::none;
    unsigned operation = 0;
};
enum class Op { read_primary, write_backup, read_backup, write_primary, write_power };

struct Gate {
    Plan plan{};
    bool on = true;
    unsigned executed = 0;
    std::array<Op,8> operations{};
    void arm(Plan next = {}) noexcept { plan=next; on=true; executed=0; }
    bool begin(Op op) noexcept {
        if (!on || executed>=operations.size()) return false;
        if (plan.mode==Cut::before && executed==plan.operation) {
            on=false;
            return false; // no durable effect
        }
        operations[executed++]=op;
        return true;
    }
    bool finish() noexcept {
        if (executed-1==plan.operation && (plan.mode==Cut::after || plan.mode==Cut::lost_reply)) {
            on=false; // subsequent operations cannot run until power cycles
            return plan.mode==Cut::after;
        }
        return true;
    }
};

struct Slot {
    Record durable{};
    SettingsStore::Read state = SettingsStore::Read::ready;
};

// Only the durable Slot survives reconstruction; no fake in-memory settings
// owner survives a cut. The provider implements the documented atomic record
// contract, including an ambiguous return after a successful replacement.
struct Store final : SettingsStore {
    Slot &slot;
    Gate &gate;
    bool backup;
    unsigned writes = 0;
    Store(Slot &s,Gate &g,bool b) : slot(s),gate(g),backup(b) {}
    Read read(Record &out) noexcept override {
        if (!gate.begin(backup?Op::read_backup:Op::read_primary)) return Read::io;
        if (slot.state==Read::ready) out=slot.durable;
        return gate.finish()?slot.state:Read::io;
    }
    bool write(const Record &next) noexcept override {
        if (!gate.begin(backup?Op::write_backup:Op::write_primary)) return false;
        slot.durable=next;
        slot.state=Read::ready;
        ++writes;
        return gate.finish(); // commit may be durable even if result is lost
    }
};

template<std::size_t N>
std::array<Plan,1+3*N> plans() {
    std::array<Plan,1+3*N> result{};
    unsigned at=1;
    for (unsigned i=0;i<N;++i) for (auto cut : {Cut::before,Cut::after,Cut::lost_reply})
        result[at++]={cut,i};
    return result;
}

bool committed(Plan plan,unsigned operation) {
    return plan.mode==Cut::none || plan.operation>operation ||
        (plan.operation==operation && plan.mode!=Cut::before);
}
bool reported_success(Plan plan,unsigned final_operation) {
    return plan.mode==Cut::none || (plan.mode==Cut::after && plan.operation==final_operation);
}
bool sequence(const Gate &gate, const std::array<Op,5> &expected, unsigned n, Plan plan) {
    const auto completed=plan.mode==Cut::none ? n :
        plan.operation + (plan.mode==Cut::before ? 0u : 1u);
    CHECK(gate.executed==completed);
    for (unsigned i=0;i<completed;++i) CHECK(gate.operations[i]==expected[i]);
    return true;
}
bool verify(const void *,std::u16string_view pin) noexcept {return pin==u"qa";}
bool submit(LockFlow &flow,std::u16string_view text) {
    for (auto c:text) if(!flow.type(c)) return false;
    return flow.press(K::enter);
}
bool open_settings(LockFlow &flow) {
    return flow.screen()==S::menu && flow.press(K::down)&&flow.press(K::down)&&flow.press(K::down)&&
        flow.press(K::enter)&&flow.screen()==S::settings;
}
SettingsValues defaults(int brightness) {
    SettingsValues base{};
    base.brightness=brightness;
    base.accent=2;
    base.quick_lock=true;
    base.auto_lock=AutoLock::minute1;
    return base;
}

bool restart(Slot &primary, Slot &backup, const SettingsValues &expected, bool recovered) {
    Gate gate; Store a(primary,gate,false), b(backup,gate,true);
    LastGoodSettingsStore mirror(a,b);
    LockFlow boot(verify,nullptr,Card{false},true);
    boot.load_settings(mirror);
    CHECK(boot.screen()==S::lock&&boot.brightness()==expected.brightness&&boot.quick_lock());
    CHECK(boot.auto_lock()==expected.auto_lock&&boot.accent_index()==expected.accent);
    CHECK(boot.settings_integrity()==(recovered?ConfigurationIntegrity::recovered:ConfigurationIntegrity::crc_valid));
    CHECK(submit(boot,u"wrong")&&boot.screen()==S::lock);
    CHECK(submit(boot,u"qa")&&boot.screen()==(recovered?S::recovery:S::menu));
    CHECK(!a.writes&&!b.writes);
    return true;
}

// Write through the actual authenticated settings entry point. The expected
// result depends on the durable replacement boundary, not the UI return code.
bool update(Slot &primary,Slot &backup,SettingsValues &current, Plan plan) {
    Gate gate; Store a(primary,gate,false), b(backup,gate,true);
    LastGoodSettingsStore mirror(a,b);
    LockFlow flow(verify,nullptr,Card{false},true);
    flow.load_settings(mirror);
    CHECK(submit(flow,u"qa")&&open_settings(flow));
    CHECK(flow.press(K::left));
    auto next=current; next.brightness-=10;
    CHECK(flow.brightness()==next.brightness);
    gate.arm(plan);
    CHECK(flow.press(K::commands));
    CHECK(flow.settings_status()==(reported_success(plan,4)?SettingsStatus::saved:SettingsStatus::failed));
    constexpr std::array<Op,5> order{Op::read_primary,Op::write_backup,Op::read_backup,Op::write_primary,Op::read_primary};
    CHECK(sequence(gate,order,5,plan));
    const auto old=SettingsStore::encode(current);
    if (committed(plan,1)) CHECK(backup.durable==old && b.writes==1);
    else CHECK(b.writes==0);
    if (committed(plan,3)) {
        CHECK(a.writes==1&&primary.durable==SettingsStore::encode(next));
        current=next;
    } else CHECK(!a.writes&&primary.durable==old);
    CHECK(primary.state==SettingsStore::Read::ready&&backup.state==SettingsStore::Read::ready);
    return true;
}

bool settings_matrix() {
    scenario=1;
    const auto cases=plans<5>();
    // Two consecutive transactions, with a true owner reconstruction between
    // them. Distinct previous/next generations expose incorrect backup rotation.
    for (const auto first:cases) for(const auto second:cases) {
        ++index;
        auto current=defaults(80);
        Slot primary{SettingsStore::encode(current)},backup{SettingsStore::encode(defaults(90))};
        CHECK(update(primary,backup,current,first));
        CHECK(restart(primary,backup,current,false));
        CHECK(update(primary,backup,current,second));
        CHECK(restart(primary,backup,current,false));
    }
    CHECK(index==256);
    std::printf("Settings: %u pairs, 512 transactions/restarts; all five protocol boundaries and lost replies.\n",index);
    return true;
}

bool recovery_matrix() {
    scenario=2;
    const auto value=defaults(70);
    const auto good=SettingsStore::encode(value);
    const auto cases=plans<3>();
    unsigned traces=0;
    for(auto initial : {SettingsStore::Read::missing,SettingsStore::Read::invalid,SettingsStore::Read::io,SettingsStore::Read::ready})
        for(const auto plan:cases) {
            ++index;++traces;
            Slot primary{good,initial},backup{good};
            if(initial==SettingsStore::Read::ready) primary.durable[5]^=1; // valid-length transport, corrupt CRC
            const auto prior=primary.durable;
            {
                Gate gate; Store a(primary,gate,false), b(backup,gate,true);
                LastGoodSettingsStore mirror(a,b);
                LockFlow flow(verify,nullptr,Card{false},true);
                flow.load_settings(mirror);
                CHECK(flow.settings_integrity()==ConfigurationIntegrity::recovered&&flow.screen()==S::lock);
                CHECK(submit(flow,u"wrong")&&flow.screen()==S::lock && !a.writes && !b.writes);
                CHECK(submit(flow,u"qa")&&flow.screen()==S::recovery);
                CHECK(flow.press(K::commands)&&flow.reset_settings_notice()==ResetSettingsNotice::confirm);
                // Interrupt precisely across restoration of primary, which must
                // never consume or rotate the sole valid backup.
                gate.arm(plan);
                CHECK(flow.press(K::enter));
                CHECK(flow.reset_settings_notice()==(reported_success(plan,2)?ResetSettingsNotice::restored:ResetSettingsNotice::failed));
                constexpr std::array<Op,5> order{Op::read_primary,Op::write_primary,Op::read_primary,Op::read_primary,Op::read_primary};
                CHECK(sequence(gate,order,3,plan));
                CHECK(!b.writes&&backup.durable==good);
                if(committed(plan,1)) CHECK(a.writes==1&&primary.state==SettingsStore::Read::ready&&primary.durable==good);
                else CHECK(!a.writes&&primary.state==initial&&primary.durable==prior);
            }
            CHECK(restart(primary,backup,value,!committed(plan,1)));
        }
    CHECK(traces==40);
    std::printf("Recovery: %u interruptions of authenticated restore; sole valid backup never overwritten.\n",traces);
    return true;
}

struct PowerSlot {
    PowerStore::Record durable{};
    PowerStore::Read state=PowerStore::Read::ready;
};
struct Energy final:PowerStore {
    PowerSlot &slot;
    Gate &gate;
    unsigned writes=0;
    Energy(PowerSlot &s,Gate &g):slot(s),gate(g){}
    Read read(Record &out) noexcept override {
        // Load occurs before arming and after a reconstructed restart.
        if(!gate.on) return Read::io;
        if(slot.state==Read::ready) out=slot.durable;
        return slot.state;
    }
    bool write(const Record &record) noexcept override {
        if(!gate.begin(Op::write_power)) return false;
        slot.durable=record; slot.state=Read::ready; ++writes;
        return gate.finish();
    }
};

bool reboot_energy(PowerSlot &slot,PowerSaved expected) {
    Gate gate; Energy store(slot,gate);
    PreviewPower restarted(store);
    restarted.load(100);
    PowerSaved decoded{};
    CHECK(PowerStore::decode(slot.durable,decoded)&&decoded==expected);
    CHECK(restarted.profile()==expected.profile&&restarted.manager().state()==PowerState::active);
    // ResumeHint is metadata only; it is not an authenticated-session token.
    LockFlow locked(verify,nullptr,Card{false},true);
    CHECK(locked.screen()==S::lock&&submit(locked,u"wrong")&&locked.screen()==S::lock);
    CHECK(store.writes==0);
    return true;
}

bool power_matrix() {
    scenario=3;
    const auto cases=plans<1>();
    unsigned traces=0;
    for(const auto save_plan:cases) for(const auto checkpoint_plan:cases)
        for(auto reason:{ShutdownReason::requested,ShutdownReason::battery})
            for(auto hint:{ResumeHint::lock,ResumeHint::menu,ResumeHint::terminal,ResumeHint::files,ResumeHint::apps,ResumeHint::other}) {
                ++index;++traces;
                PowerSaved old{{30,180,20},ResumeHint::lock,false};
                PowerSaved next=old;
                next.profile.idle_seconds=60;
                PowerSlot slot{PowerStore::encode(old)};
                {
                    Gate gate; Energy store(slot,gate);
                    PreviewPower p(store);
                    p.load(0); p.select(1);
                    CHECK(p.adjust(1)&&p.draft()==next.profile);
                    gate.arm(save_plan);
                    const bool returned=p.save(1);
                    // An 'after' cut happens after the only write returns true.
                    CHECK(returned==(save_plan.mode==Cut::none||save_plan.mode==Cut::after));
                    CHECK(p.status()==(returned?SettingsStatus::saved:SettingsStatus::failed));
                    CHECK(p.profile()==(returned?next.profile:old.profile));
                    CHECK(store.writes==static_cast<unsigned>(committed(save_plan,0)));
                }
                auto current=committed(save_plan,0)?next:old;
                CHECK(reboot_energy(slot,current));
                PowerSaved checkpoint{current.profile,hint,true};
                {
                    Gate gate; Energy store(slot,gate);
                    PreviewPower p(store);p.load(10);
                    CHECK(p.manager().request_shutdown(reason,11));
                    gate.arm(checkpoint_plan);
                    const bool returned=p.checkpoint(hint,12);
                    CHECK(returned==(checkpoint_plan.mode==Cut::none||checkpoint_plan.mode==Cut::after));
                    CHECK(p.manager().off()==returned&&p.manager().checkpoint_failed()!=returned);
                    CHECK(store.writes==static_cast<unsigned>(committed(checkpoint_plan,0)));
                }
                CHECK(reboot_energy(slot,committed(checkpoint_plan,0)?checkpoint:current));
            }
    CHECK(traces==192);
    std::printf("Power: %u save/checkpoint pairs, 384 transactions/restarts; all six resume hints and both shutdown reasons.\n",traces);
    return true;
}
} // namespace

int main(int argc,char **argv) {
    if(argc!=2) return 2;
    const std::string_view mode(argv[1]);
    if(mode=="settings") return settings_matrix()?0:1;
    if(mode=="recovery") return recovery_matrix()?0:1;
    if(mode=="power") return power_matrix()?0:1;
    return 2;
}
