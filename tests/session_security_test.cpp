#include "basalt/last_good_settings.hpp"
#include "basalt/lock_flow.hpp"
#include "preview_power.hpp"
#include "preview_state.hpp"
#include "runtime_snapshot.hpp"
#include "sim_card.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <string_view>

namespace {
using namespace basalt;
using namespace basalt::preview;
using K = LockKey;
using S = LockScreen;
using E = Card::Error;
std::uint64_t clock_ms = 100;
unsigned phase = 0, reboots = 0, attack_runs = 0;
unsigned blocked_keys = 0, rejected_commands = 0;
std::uint64_t now() noexcept { return clock_ms; }
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "phase=%u line=%d: %s\n", phase, __LINE__, #x); return false; } } while (false)

struct Store final : SettingsStore {
    Record record{};
    Read status = Read::ready;
    unsigned reads = 0, writes = 0;
    Store() {
        SettingsValues value{};
        value.quick_lock = true;
        value.auto_lock = AutoLock::minute1;
        value.unlock_destination = UnlockDestination::terminal;
        record = encode(value);
    }
    Read read(Record &out) noexcept override { ++reads; out = record; return status; }
    bool write(const Record &next) noexcept override { ++writes; record = next; status = Read::ready; return true; }
};

struct History final : HistoryStore {
    Record record{};
    unsigned reads = 0, writes = 0, erases = 0;
    Read read(Record &out) noexcept override { ++reads; out = record; return writes ? Read::ready : Read::missing; }
    bool write(const Record &next) noexcept override { ++writes; record = next; return true; }
    bool erase() noexcept override { ++erases; record = {}; return true; }
};

struct Media final : Card::Provider {
    SimCard card{};
    mutable unsigned reads = 0, stats = 0, lists = 0, spaces = 0;
    unsigned writes = 0, ejections = 0, reconnects = 0;
    bool mounted() const noexcept override { return card.mounted(); }
    Card::StorageState storage_state() const noexcept override { return card.storage_state(); }
    E stat(const char *p, Card::Info &out) const noexcept override { ++stats; return card.stat(p,out); }
    E list(const char *p, Card::Visit v, void *ctx) const noexcept override { ++lists; return card.list(p,v,ctx); }
    E read(const char *p, std::uint64_t off, char *out, std::size_t cap, std::size_t &got) const noexcept override {
        ++reads; return card.read(p,off,out,cap,got);
    }
    E space(Card::Space &out) const noexcept override { ++spaces; return card.space(out); }
    E eject() noexcept override { ++ejections; return card.eject(); }
    E reconnect() noexcept override { ++reconnects; return card.reconnect(); }
    E mutate(Card::Write op, const char *from, const char *to) noexcept override {
        ++writes; return card.mutate(op,from,to);
    }
    bool writable_editor() const noexcept override { return true; }
    E replace_text(const char *p, std::string_view text) noexcept override { ++writes; return card.replace_text(p,text); }
    E append_note(std::string_view text) noexcept override { ++writes; return card.append_note(text); }
};

struct Network final : NetworkDiagnostics {
    unsigned reads = 0, starts = 0, polls = 0;
    const char *label() const noexcept override { return "SIM"; }
    bool ipv4(NetworkInfo &out) noexcept override { ++reads; out = {{192,0,2,1},{255,255,255,0}}; return true; }
    bool interfaces(Visit, void *) noexcept override { ++reads; return true; }
    PingStart start_ping(IPv4, std::uint16_t) noexcept override { ++starts; return PingStart::started; }
    PingReply poll_ping() noexcept override { ++polls; return {PingStatus::reply, 1}; }
};

struct Ssh final : SshClient {
    unsigned starts = 0, polls = 0, cancels = 0;
    SshStart start(const SshTarget &) noexcept override { ++starts; return SshStart::started; }
    SshState poll() noexcept override { ++polls; return SshState::running; }
    void cancel() noexcept override { ++cancels; }
};

struct Credential {
    std::u16string pin = u"qa";
    mutable unsigned checks = 0;
    unsigned changes = 0;
    static bool verify(const void *ctx, std::u16string_view value) noexcept {
        const auto &c = *static_cast<const Credential *>(ctx);
        ++c.checks;
        return value == c.pin;
    }
    static CredentialChange change(void *ctx, std::u16string_view old, std::u16string_view next) noexcept {
        auto &c = *static_cast<Credential *>(ctx);
        ++c.changes;
        if (old != c.pin) return CredentialChange::denied;
        c.pin = next;
        return CredentialChange::saved;
    }
};

struct Rig {
    Store store, backup;
    LastGoodSettingsStore mirror{store,backup};
    Media media;
    Network net;
    Ssh ssh;
    History history;
    Credential credential;
    LockFlow flow{Credential::verify, &credential, Card{media}, true, &net, &ssh, &history};
    EventLog journal{clock_ms};
    PowerManager power;
    unsigned probes = 0;

    static void probe(void *ctx, ResourceSample &out) noexcept {
        auto &r = *static_cast<Rig *>(ctx);
        ++r.probes;
        out.sd_mounted = r.media.mounted() ? ResourceSample::State::yes : ResourceSample::State::no;
        Card::Space info{};
        if (r.media.space(info) == E::none) { out.sd_free = info.free; out.sd_total = info.total; }
    }
    void start(bool safe = false) noexcept {
        flow.set_clocks(now,nullptr);
        flow.set_event_log(&journal);
        flow.set_change_key(Credential::change,&credential);
        flow.set_rebooter([]() noexcept { ++reboots; });
        flow.set_monitor_probe(ResourceMonitor::Source::windows,probe,this);
        flow.load_settings(mirror,safe);
        power.activity(clock_ms);
    }
    bool key(K k) { return flow.press(k); }
    bool text(std::u16string_view s) {
        for (auto c : s) if (!flow.type(c)) return false;
        return true;
    }
    bool submit(std::u16string_view s) { return text(s) && key(K::enter); }
    // Count provider calls, not just successful mutations.
    auto activity() const noexcept {
        return std::array<unsigned,17>{store.reads,store.writes,backup.reads,backup.writes,media.reads,
            media.stats,media.lists,media.spaces,media.writes,media.ejections,media.reconnects,
            history.reads,history.writes,history.erases,net.reads,net.starts,net.polls};
    }
    auto sensitive() const noexcept {
        return std::array<unsigned,5>{ssh.starts,ssh.polls,ssh.cancels,credential.changes,reboots};
    }
};

bool equal_frames(const UiState &a, const UiState &b, bool black = false) {
    std::array<std::uint16_t,screen_width+2> lhs{}, rhs{};
    for (int y=0;y<screen_height;++y) {
        lhs.front()=lhs.back()=rhs.front()=rhs.back()=0x5aa5;
        render_row(a,y,lhs.data()+1);
        render_row(b,y,rhs.data()+1);
        CHECK(lhs.front()==0x5aa5 && lhs.back()==0x5aa5 && rhs.front()==0x5aa5 && rhs.back()==0x5aa5);
        CHECK(lhs==rhs);
        if (black) CHECK(std::all_of(lhs.begin()+1,lhs.end()-1,[](auto color){return color==0;}));
    }
    return true;
}

bool hidden(Rig &a, Rig &b) {
    CHECK(a.flow.screen()==S::lock && b.flow.screen()==S::lock);
    auto ha=ui_state(a.flow), hb=ui_state(b.flow);
    CHECK(ha.screen==Screen::lock && hb.screen==Screen::lock);
    CHECK(!ha.terminal&&!ha.files&&!ha.editor&&!ha.viewer&&!ha.monitor&&!ha.storage);
    CHECK(!hb.terminal&&!hb.files&&!hb.editor&&!hb.viewer&&!hb.monitor&&!hb.storage);
    CHECK(equal_frames(ha,hb));
    // The ADV adapter borrows internal models in every screen; they are not external
    // serialized buffers. Verify what it actually draws, without dereferencing private models.
    CHECK(equal_frames(device::snapshot(a.flow,true,nullptr),device::snapshot(b.flow,true,nullptr)));
    return true;
}

bool attack(Rig &r) {
    CHECK(r.flow.screen()==S::lock);
    ++attack_runs;
    const auto frozen=r.activity();
    const auto sensitive=r.sensitive();
    const auto settings=r.store.record;
    const auto history=r.history.record;
    const auto pin=r.credential.pin;
    // Every declared key except typing authentication data. Exercise repeated
    // modal and editing shortcuts, bare confirmation, session toggle and help.
    constexpr std::array keys{K::backspace,K::enter,K::escape,K::left,K::right,K::up,K::down,
        K::help,K::commands,K::clear,K::tab,K::output_older,K::output_newer,K::output_latest,
        K::line_home,K::line_end,K::word_left,K::word_right,K::erase_word_left,K::erase_word_right,
        K::history_search,K::select_left,K::select_right,K::select_up,K::select_down,K::editor_mark,
        K::editor_copy,K::editor_cut,K::editor_paste,K::editor_undo,K::editor_redo,K::editor_find,
        K::editor_replace,K::editor_next,K::editor_go,K::editor_delete,K::quick_lock,K::sessions};
    for (unsigned round=0;round<4;++round) {
        for (auto k : keys) {
            r.key(k); ++blocked_keys;
            CHECK(r.flow.screen()==S::lock && !r.flow.session_view().enabled);
            CHECK(!r.flow.open_security_settings());
            CHECK(!r.flow.poll_network() && !r.flow.poll_app() && !r.flow.poll_wifi() &&
                !r.flow.poll_viewer() && !r.flow.poll_monitor(static_cast<std::uint32_t>(clock_ms)));
        }
        // Real commands remain unauthenticated PIN attempts, not shell dispatch.
        for (auto input : {u"si",u"rm",u"reboot",u"poweroff",u"history",u"integrity",u"wrong"}) {
            CHECK(r.submit(input) && r.flow.screen()==S::lock && r.flow.invalid());
            ++rejected_commands;
        }
        std::array<char,ResourceMonitor::report_capacity+2> report{};
        report.front()=report.back()='!';
        CHECK(!r.flow.monitor().report_open());
        CHECK(!r.flow.monitor().copy_report(report.data()+1,ResourceMonitor::report_capacity,&r.flow.hardware_capabilities()));
        CHECK(report[0]=='!'&&report[1]==0&&report.back()=='!');
    }
    CHECK(r.activity()==frozen && r.sensitive()==sensitive && r.store.record==settings &&
        r.history.record==history && r.credential.pin==pin);
    return true;
}

bool privacy() {
    clock_ms=100; phase=1;
    Rig a,b; a.start(); b.start();
    CHECK(a.submit(u"qa")&&b.submit(u"qa"));
    // Positive controls: genuinely different live command output and private drafts.
    CHECK(a.submit(u"echo PRIVATE_ALPHA")&&b.submit(u"echo PRIVATE_BETA"));
    CHECK(std::string_view(a.flow.shell().lines()[0].value.data())!=std::string_view(b.flow.shell().lines()[0].value.data()));
    CHECK(a.submit(u"pwd")&&b.submit(u"pwd"));
    CHECK(a.key(K::quick_lock)&&b.key(K::quick_lock)&&hidden(a,b));
    CHECK(a.text(u"ab")&&b.text(u"xy")&&hidden(a,b)); // same masked length, different PIN bytes
    CHECK(a.key(K::enter)&&b.key(K::enter)&&hidden(a,b));
    CHECK(attack(a)&&attack(b)&&hidden(a,b));
    CHECK(a.submit(u"qa")&&b.submit(u"qa"));
    CHECK(a.flow.screen()==S::terminal&&b.flow.screen()==S::terminal);
    CHECK(a.submit(u"edit /sd/docs/nota.txt")&&b.submit(u"edit /sd/docs/nota.txt"));
    CHECK(a.text(u"PRIVATE_ALPHA")&&b.text(u"PRIVATE_BETA"));
    CHECK(a.flow.editor().dirty()&&b.flow.editor().dirty()&&a.flow.editor().content()!=b.flow.editor().content());
    CHECK(a.key(K::quick_lock)&&b.key(K::quick_lock)&&hidden(a,b));
    CHECK(attack(a)&&attack(b)&&hidden(a,b));
    CHECK(a.submit(u"qa")&&b.submit(u"qa"));
    CHECK(a.flow.screen()==S::editor&&b.flow.screen()==S::editor);
    CHECK(a.flow.editor().content().substr(0,13)=="PRIVATE_ALPHA"&&b.flow.editor().content().substr(0,12)=="PRIVATE_BETA");
    // Discard drafts explicitly; then test a real cached viewer row and its
    // invalidation by removal while the lock has already hidden the document.
    CHECK(a.media.card.replace_text("/sd/largo.txt","PRIVATE_VIEW_A\n")==E::none);
    CHECK(b.media.card.replace_text("/sd/largo.txt","PRIVATE_VIEW_B\n")==E::none);
    for (auto r : {&a,&b}) {
        CHECK(r->key(K::escape)&&r->key(K::escape)&&r->flow.screen()==S::terminal);
        CHECK(r->submit(u"ver /sd/largo.txt")&&r->flow.screen()==S::viewer);
        for (unsigned i=0;i<32&&r->flow.viewer().busy();++i) r->flow.poll_viewer();
        CHECK(!r->flow.viewer().busy());
    }
    CHECK(std::string_view(a.flow.viewer().row(0))=="PRIVATE_VIEW_A"&&
        std::string_view(b.flow.viewer().row(0))=="PRIVATE_VIEW_B");
    CHECK(a.key(K::quick_lock)&&b.key(K::quick_lock)&&hidden(a,b));
    for (auto r : {&a,&b}) {
        const auto before=r->activity();
        r->media.card.set_present(false); r->flow.storage_changed(false);
        CHECK(!*r->flow.viewer().row(0)&&r->activity()==before&&attack(*r));
        CHECK(r->submit(u"qa")&&r->flow.screen()==S::terminal);
    }
    a.flow.power_off(); b.flow.power_off();
    CHECK(a.flow.screen()==S::powered_off&&b.flow.screen()==S::powered_off);
    CHECK(a.flow.editor().content().empty()&&b.flow.editor().content().empty());
    CHECK(a.flow.shell().history_size()==0&&b.flow.shell().history_size()==0);
    CHECK(equal_frames(ui_state(a.flow),ui_state(b.flow),true));
    CHECK(equal_frames(device::snapshot(a.flow,true,nullptr),device::snapshot(b.flow,true,nullptr),true));
    const auto frozen=a.activity();
    a.text(u"qa"); a.key(K::enter); a.key(K::sessions); a.flow.poll_network();
    CHECK(a.flow.screen()==S::powered_off&&a.activity()==frozen);
    std::puts("Two distinct private histories/drafts; matching full RGB565 lock and off frames on preview and ADV projection.");
    return true;
}

bool sensitive_actions() {
    clock_ms=100; phase=2; reboots=0;
    Rig r; r.start();
    CHECK(r.submit(u"qa")&&r.submit(u"rm /sd/readme.txt")&&r.flow.shell().confirming_remove());
    CHECK(r.key(K::quick_lock)&&attack(r)&&r.media.writes==0);
    CHECK(r.submit(u"qa")&&r.key(K::escape)&&r.media.writes==0);
    CHECK(r.submit(u"reboot")&&r.flow.shell().confirming_poweroff());
    CHECK(r.key(K::quick_lock)&&attack(r)&&reboots==0);
    CHECK(r.submit(u"qa")&&r.key(K::escape)&&reboots==0);
    CHECK(r.submit(u"poweroff")&&r.flow.shell().confirming_poweroff());
    CHECK(r.key(K::quick_lock)&&attack(r));
    CHECK(r.submit(u"qa")&&r.key(K::escape));
    CHECK(r.submit(u"monitor")&&r.key(K::down)&&r.key(K::commands));
    r.flow.poll_monitor(static_cast<std::uint32_t>(clock_ms));
    CHECK(r.flow.storage().active()&&r.flow.storage().valid()&&r.key(K::enter)&&r.flow.storage().confirming());
    // A confirmation event at the exact timeout must lock before touching the card.
    clock_ms+=60000;
    CHECK(r.key(K::enter)&&r.flow.screen()==S::lock&&!r.flow.storage().active()&&!r.media.ejections);
    CHECK(attack(r)&&r.submit(u"qa")&&r.flow.screen()==S::monitor);
    CHECK(r.key(K::escape)&&r.flow.screen()==S::terminal&&r.key(K::escape)&&r.flow.screen()==S::menu);
    CHECK(r.flow.open_security_settings()&&r.key(K::down)&&r.key(K::enter)&&r.flow.screen()==S::change_key);
    CHECK(r.submit(u"qa")&&r.submit(u"New-Synthetic-123")&&r.flow.key_change_stage()==KeyChangeStage::confirmation);
    CHECK(r.key(K::quick_lock)&&r.flow.key_change_length()==0&&attack(r)&&r.credential.changes==0);
    CHECK(r.submit(u"New-Synthetic-123")&&r.flow.screen()==S::lock);
    CHECK(r.submit(u"qa")&&r.flow.screen()==S::menu&&r.credential.changes==0);
    CHECK(r.flow.open_security_settings()&&r.key(K::down)&&r.key(K::enter));
    CHECK(r.submit(u"wrong")&&r.submit(u"New-Synthetic-123")&&r.submit(u"New-Synthetic-123"));
    CHECK(r.flow.security_notice()==SecurityNotice::denied&&r.credential.pin==u"qa"&&r.credential.changes==1);
    CHECK(!r.media.writes&&!r.media.ejections&&!r.media.reconnects&&!reboots);
    std::puts("Delete, reboot, poweroff, eject and key-change confirmations cannot execute through the lock; denied old credential retains key.");
    return true;
}

bool recovery() {
    clock_ms=100; phase=3;
    for (unsigned mode=0;mode<3;++mode) {
        Rig r;
        if (mode!=0) r.store.record[5]^=1;
        if (mode==2) r.backup.record[5]^=1;
        r.start(mode==0);
        const auto primary=r.store.record, backup=r.backup.record;
        CHECK(attack(r)&&r.submit(u"qa")&&r.flow.screen()==S::recovery);
        if (mode==0) CHECK(r.flow.safe_boot()&&r.flow.recovery_fault()==RecoveryFault::boot_interrupted);
        if (mode==1) CHECK(r.flow.recovery_fault()==RecoveryFault::settings_recovered);
        if (mode==2) CHECK(r.flow.recovery_fault()==RecoveryFault::settings_invalid);
        if (mode!=0) CHECK(r.key(K::commands)&&r.flow.reset_settings_notice()==ResetSettingsNotice::confirm);
        if (mode==2) {
            // Corrupt both slots: defaults do not enable quick-lock. Cancel explicitly,
            // then use the real menu lock rather than pretending the feature is enabled.
            CHECK(r.key(K::escape)&&r.key(K::escape)&&r.flow.screen()==S::menu);
            CHECK(r.key(K::escape)&&attack(r));
        } else CHECK(r.key(K::quick_lock)&&attack(r));
        CHECK(r.store.record==primary&&r.backup.record==backup&&r.store.writes==0&&r.backup.writes==0);
        CHECK(r.submit(u"qa")&&r.flow.screen()==S::recovery&&r.flow.reset_settings_notice()==ResetSettingsNotice::none);
        CHECK(r.key(K::escape)&&r.flow.screen()==S::menu);
        CHECK(!r.flow.session_view().enabled);
        CHECK(r.key(K::enter)&&r.flow.screen()==S::terminal&&r.submit(u"monitor"));
        CHECK(r.key(K::down)&&!r.key(K::commands)&&!r.flow.storage().active()&&!r.media.ejections);
        if (mode==2) CHECK(r.key(K::escape)&&r.submit(u"lock")&&attack(r));
        else CHECK(r.key(K::quick_lock)&&attack(r));
    }
    std::puts("Safe boot, recovered backup and two corrupt slots require authentication; interrupted reset never persists; storage controls blocked.");
    return true;
}

bool parked_wake() {
    clock_ms=100; phase=4;
    Rig a,b; a.start(); b.start();
    CHECK(a.submit(u"qa")&&b.submit(u"qa"));
    CHECK(a.submit(u"edit /sd/docs/nota.txt")&&b.submit(u"edit /sd/docs/nota.txt"));
    CHECK(a.text(u"ALPHA")&&b.text(u"BETA"));
    for (auto r : {&a,&b}) {
        CHECK(r->key(K::sessions)&&r->key(K::enter)&&r->flow.screen()==S::apps);
        CHECK(r->key(K::enter)&&r->flow.screen()==S::app_tool);
    }
    CHECK(a.submit(u"6*7")&&b.submit(u"8*9"));
    CHECK(std::string_view(a.flow.apps().result())=="42"&&std::string_view(b.flow.apps().result())=="72");
    // Match preview order: auth expiry before energy wake, waking key consumed.
    clock_ms+=120000;
    for (auto r : {&a,&b}) {
        r->flow.poll_auto_lock(); r->power.update(clock_ms);
        CHECK(r->flow.screen()==S::lock&&r->power.off()&&!r->flow.session_view().enabled);
        CHECK(r->flow.app_lifecycle().state()==AppState::suspended);
        const auto before=r->activity();
        r->media.card.set_present(false); r->flow.storage_changed(false);
        r->flow.observe_memory_margin(diagnostic_heap_critical);
        r->media.card.set_present(true); r->flow.storage_changed(true);
        CHECK(r->flow.screen()==S::lock&&r->activity()==before);
    }
    auto ha=ui_state(a.flow),hb=ui_state(b.flow);
    ha.screen=hb.screen=Screen::powered_off;
    CHECK(equal_frames(ha,hb,true));
    for (auto r : {&a,&b}) {
        CHECK(r->power.activity(clock_ms)&&r->flow.password_length()==0);
        CHECK(attack(*r));
    }
    CHECK(hidden(a,b));
    for (auto r : {&a,&b}) {
        CHECK(r->submit(u"qa")&&r->flow.screen()==S::app_tool&&r->flow.app_lifecycle().foreground());
        CHECK(r->key(K::sessions)&&r->key(K::enter)&&r->flow.screen()==S::editor);
        CHECK(r->flow.editor().dirty()&&!r->flow.editor().writable());
        CHECK(r->key(K::commands)&&!r->media.writes);
    }
    CHECK(a.flow.editor().content().substr(0,5)=="ALPHA"&&b.flow.editor().content().substr(0,4)=="BETA");
    for (auto r : {&a,&b}) {
        CHECK(r->key(K::sessions)&&r->key(K::enter)&&r->flow.screen()==S::app_tool);
        CHECK(r->key(K::escape)&&r->flow.screen()==S::apps&&r->flow.app_lifecycle().last_exit()==AppExit::returned);
    }
    std::puts("Private parked drafts and app results preserved only after PIN; sleep/wake, RAM degradation and replacement media never expose/overwrite.");
    return true;
}

bool tasks_report() {
    clock_ms=100; phase=5;
    Rig r; CHECK(r.media.card.replace_text("/sd/largo.txt",std::string(1024,'a'))==E::none);
    r.start(); CHECK(r.submit(u"qa"));
    CHECK(r.submit(u"ssh qa@192.0.2.1")&&r.flow.shell().ssh_active()&&r.ssh.starts==1);
    CHECK(r.key(K::quick_lock)&&!r.flow.shell().ssh_active()&&r.ssh.cancels==1&&attack(r));
    CHECK(r.submit(u"qa")&&r.submit(u"ping -c 3 192.0.2.1")&&r.flow.shell().ping_pending());
    CHECK(r.key(K::quick_lock)&&attack(r)); // no extra ping sends or polls while locked
    CHECK(r.submit(u"qa")&&r.key(K::escape));
    CHECK(r.submit(u"integrity /sd/readme.txt")&&r.flow.shell().integrity_pending());
    CHECK(r.key(K::quick_lock)&&!r.flow.shell().integrity_pending()&&attack(r));
    CHECK(r.submit(u"qa")&&r.submit(u"grep Basalt /sd/largo.txt")&&r.flow.shell().searching());
    CHECK(r.key(K::quick_lock)&&!r.flow.shell().searching()&&attack(r));
    CHECK(r.submit(u"qa")&&r.submit(u"history save")&&r.submit(u"pwd"));
    const auto saved=r.history.record;
    const auto saved_count=r.history.writes;
    CHECK(r.submit(u"echo SECRET_TOKEN_XYZ")&&r.submit(u"grep hidden /sd/largo.txt"));
    CHECK(r.key(K::escape)&&r.history.record==saved&&r.history.writes==saved_count);
    CHECK(r.submit(u"monitor"));
    r.flow.set_firmware_version([]() noexcept { return "SECRET_TOKEN_XYZ /sd/private 192.0.2.1"; });
    r.flow.poll_monitor(static_cast<std::uint32_t>(clock_ms));
    CHECK(r.key(K::help)&&r.flow.monitor().report_open());
    std::array<char,ResourceMonitor::report_capacity> report{};
    CHECK(r.flow.monitor().copy_report(report.data(),report.size(),&r.flow.hardware_capabilities()));
    const std::string_view value(report.data());
    for (auto forbidden : {"SECRET_TOKEN_XYZ","hidden","/sd","192.0.2.1","echo","grep"})
        CHECK(value.find(forbidden)==value.npos);
    CHECK(r.key(K::quick_lock)&&attack(r)&&r.submit(u"qa")&&!r.flow.monitor().report_open());
    CHECK(!r.media.writes&&!r.store.writes&&!r.credential.changes);
    std::puts("SSH, search, integrity cancel on lock; ping polling suspended; private arguments excluded from history store and report.");
    return true;
}
} // namespace

int main(int argc,char **argv) {
    if (argc!=2) return 2;
    const std::string_view mode(argv[1]);
    bool ok = false;
    if (mode=="privacy") ok=privacy();
    else if (mode=="actions") ok=sensitive_actions();
    else if (mode=="recovery") ok=recovery();
    else if (mode=="parked-wake") ok=parked_wake();
    else if (mode=="tasks-report") ok=tasks_report();
    else return 2;
    if (ok) std::printf("%u lock attack runs: %u key events, %u rejected command-as-PIN attempts; zero provider actions\n",attack_runs,blocked_keys,rejected_commands);
    return ok?0:1;
}
