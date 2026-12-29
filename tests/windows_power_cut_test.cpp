#include "windows_settings.hpp"
#include "windows_power.hpp"
#include "windows_theme.hpp"
#include "preview_power.hpp"
#include "basalt/lock_flow.hpp"

#include <windows.h>
#include <array>
#include <cstdio>
#include <filesystem>
#include <exception>
#include <fstream>
#include <string>
#include <string_view>

namespace {
using namespace basalt;
using namespace basalt::preview;
namespace fs=std::filesystem;
using Record=SettingsStore::Record;
using K=LockKey;
using S=LockScreen;
unsigned phase=0,prefix=0;
#define CHECK(x) do { if(!(x)) { std::fprintf(stderr,"phase=%u stage_prefix=%u line=%d: %s\n",phase,prefix,__LINE__,#x); return false; } } while(false)

struct Fixture {
    fs::path directory;
    fs::path path(const wchar_t *name) const { return directory/name; }
    fs::path stage(const wchar_t *name) const { auto p=path(name); p+=L".tmp-cut-test"; return p; }
    ~Fixture() {
        // This directory was created exclusively by the test. Remove only
        // the known canonical/fixture paths; do not recursively delete.
        std::error_code e;
        for(auto f:{L"preview-settings.bin",L"preview-settings-last-good.bin",L"preview-power.bin",
                    L"preview-history.bin",L"preview-appearance.bin",L"preview-credential.bin"}) {
            fs::remove(path(f),e);fs::remove(stage(f),e);
        }
        fs::remove(directory,e);
    }
};
bool stage_prefix(const fs::path &path,const Record &record,unsigned count) {
    std::ofstream out(path,std::ios::binary|std::ios::trunc);
    out.write(reinterpret_cast<const char*>(record.data()),static_cast<std::streamsize>(count));
    out.close();
    return out.good();
}
bool marker(const Fixture &f) {
    std::ifstream in(f.path(L"preview-credential.bin"),std::ios::binary);
    std::string text;
    return std::getline(in,text)&&text=="SYNTHETIC-CREDENTIAL-MARKER";
}
struct DenyReplace {
    HANDLE handle;
    explicit DenyReplace(const fs::path &file)
        :handle(CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL,nullptr)) {}
    ~DenyReplace(){if(handle!=INVALID_HANDLE_VALUE) CloseHandle(handle);}
    bool valid()const{return handle!=INVALID_HANDLE_VALUE;}
};
bool settings_restart(const Fixture &f,Record expected) {
    WindowsSettingsStore store(f.directory);
    Record got{};
    CHECK(store.read(got)==SettingsStore::Read::ready&&got==expected);
    LockFlow boot([](const void*,std::u16string_view pin)noexcept{return pin==u"qa";},nullptr,Card{false},true);
    boot.load_settings(store);
    CHECK(boot.screen()==S::lock&&boot.brightness()==expected[5]&&boot.settings_integrity()==ConfigurationIntegrity::crc_valid);
    CHECK(boot.type(u'x')&&boot.press(K::enter)&&boot.screen()==S::lock);
    CHECK(marker(f));
    return true;
}
bool settings(const Fixture &f) {
    phase=1;
    auto values=SettingsValues{};
    values.brightness=90;
    const auto older=SettingsStore::encode(values);
    values.brightness=80;
    const auto old=SettingsStore::encode(values);
    values.brightness=70;
    const auto next=SettingsStore::encode(values);
    {
        WindowsSettingsStore store(f.directory);
        CHECK(store.write(older)&&store.write(old));
    }
    // A surviving temporary file is not authoritative even if it is complete,
    // a valid record and newer than the current canonical file.
    for(prefix=0;prefix<=SettingsStore::bytes;++prefix) {
        CHECK(stage_prefix(f.stage(L"preview-settings-last-good.bin"),old,prefix));
        CHECK(settings_restart(f,old));
        CHECK(stage_prefix(f.stage(L"preview-settings.bin"),next,prefix));
        CHECK(settings_restart(f,old));
    }
    {
        WindowsSettingsStore store(f.directory);
        // Existing backup cannot be replaced. The real Windows transport must
        // fail, rather than overwriting the authoritative primary anyway.
        DenyReplace guard(f.path(L"preview-settings-last-good.bin"));
        CHECK(guard.valid()&&!store.write(next)&&settings_restart(f,old));
        WindowsSettingsRecordStore backup(f.path(L"preview-settings-last-good.bin"));
        Record got{};
        CHECK(backup.read(got)==SettingsStore::Read::ready&&got==older);
    }
    {
        // Backup replacement succeeds but the primary commit is rejected.
        WindowsSettingsStore store(f.directory);
        DenyReplace guard(f.path(L"preview-settings.bin"));
        CHECK(guard.valid()&&!store.write(next)&&settings_restart(f,old));
        WindowsSettingsRecordStore backup(f.path(L"preview-settings-last-good.bin"));
        Record got{};
        CHECK(backup.read(got)==SettingsStore::Read::ready&&got==old);
    }
    {
        WindowsSettingsStore store(f.directory);
        CHECK(store.write(next)&&settings_restart(f,next));
    }
    // Beyond the atomic-replacement contract: if the canonical record is
    // actually truncated, the backup remains authoritative. Exercise every
    // truncated length using the real Windows reader and authenticated restore.
    for(prefix=0;prefix<SettingsStore::bytes;++prefix) {
        WindowsSettingsStore store(f.directory);
        CHECK(store.write(next));
        CHECK(stage_prefix(f.path(L"preview-settings.bin"),next,prefix));
        {
            WindowsSettingsStore fresh(f.directory);
            Record got{};
            CHECK(fresh.read(got)==SettingsStore::Read::recovered_invalid&&got==old);
            LockFlow boot([](const void*,std::u16string_view pin)noexcept{return pin==u"qa";},nullptr,Card{false},true);
            boot.load_settings(fresh);
            CHECK(boot.screen()==S::lock&&boot.settings_integrity()==ConfigurationIntegrity::recovered&&boot.brightness()==old[5]);
            CHECK(boot.type(u'x')&&boot.press(K::enter)&&boot.screen()==S::lock);
            CHECK(fs::file_size(f.path(L"preview-settings.bin"))==prefix);
            CHECK(boot.type(u'q')&&boot.type(u'a')&&boot.press(K::enter)&&boot.screen()==S::recovery);
            CHECK(boot.press(K::commands)&&boot.press(K::enter)&&boot.reset_settings_notice()==ResetSettingsNotice::restored);
            CHECK(settings_restart(f,old));
        }
        WindowsSettingsRecordStore backup(f.path(L"preview-settings-last-good.bin"));
        Record got{};
        CHECK(backup.read(got)==SettingsStore::Read::ready&&got==old);
    }
    CHECK(fs::file_size(f.stage(L"preview-settings.bin"))==SettingsStore::bytes);
    CHECK(fs::file_size(f.stage(L"preview-settings-last-good.bin"))==SettingsStore::bytes);
    std::puts("Windows settings: 52 orphan-stage prefixes, 25 actual truncated canonical lengths with authenticated backup restore, two denied replacements.");
    return true;
}

bool power(const Fixture &f) {
    phase=2;
    PowerSaved old{{30,180,20},ResumeHint::lock,false};
    PowerSaved next{old.profile,ResumeHint::terminal,true};
    const auto previous=PowerStore::encode(old), updated=PowerStore::encode(next);
    {
        WindowsPowerStore store(f.directory);
        CHECK(store.write(previous));
    }
    for(prefix=0;prefix<=PowerStore::bytes;++prefix) {
        CHECK(stage_prefix(f.stage(L"preview-power.bin"),updated,prefix));
        WindowsPowerStore store(f.directory);
        Record got{};
        CHECK(store.read(got)==PowerStore::Read::ready&&got==previous);
        PreviewPower boot(store);boot.load(50);
        CHECK(boot.profile()==old.profile&&boot.manager().state()==PowerState::active);
    }
    {
        WindowsPowerStore store(f.directory);
        PreviewPower p(store);p.load(100);
        DenyReplace guard(f.path(L"preview-power.bin"));
        CHECK(guard.valid()&&p.manager().request_shutdown(ShutdownReason::requested,101));
        CHECK(!p.checkpoint(ResumeHint::terminal,102)&&!p.manager().off()&&p.manager().checkpoint_failed());
        Record got{};
        CHECK(store.read(got)==PowerStore::Read::ready&&got==previous);
    }
    {
        WindowsPowerStore store(f.directory);
        PreviewPower p(store);p.load(200);
        CHECK(p.manager().request_shutdown(ShutdownReason::requested,201)&&p.checkpoint(ResumeHint::terminal,202));
        CHECK(p.manager().off());
        WindowsPowerStore fresh(f.directory);
        PreviewPower boot(fresh);boot.load(300);
        Record got{};
        CHECK(fresh.read(got)==PowerStore::Read::ready&&got==updated&&boot.manager().state()==PowerState::active);
    }
    // Single-slot record: a valid orphan never substitutes absent canonical
    // state, and a boot does not resume a previously authenticated screen.
    CHECK(fs::remove(f.path(L"preview-power.bin")));
    WindowsPowerStore missing(f.directory);
    Record got{};
    CHECK(missing.read(got)==PowerStore::Read::missing);
    PreviewPower boot(missing);boot.load(400);
    CHECK(boot.profile()==PowerProfile{}&&!fs::exists(f.path(L"preview-power.bin")));
    CHECK(marker(f));
    std::puts("Windows power: 26 orphan-stage prefixes, real denied checkpoint replacement, successful restart, and single-slot missing-state behavior.");
    return true;
}
bool command(Shell &shell,std::u16string_view value) {
    for(auto c:value) if(!shell.type(c)) return false;
    return shell.submit()==Shell::Result::redraw;
}
bool history_theme(const Fixture &f) {
    phase=3;
    const auto file=f.path(L"preview-history.bin");
    Record old{},next{};
    {
        WindowsHistoryStore store(file);
        Shell shell{Card{false},nullptr,nullptr,nullptr,&store};
        CHECK(command(shell,u"history save")&&command(shell,u"pwd"));
        CHECK(store.read(old)==HistoryStore::Read::ready);
        CHECK(command(shell,u"estado")&&store.read(next)==HistoryStore::Read::ready&&next!=old);
        CHECK(store.write(old));
    }
    for(prefix=0;prefix<=HistoryStore::bytes;++prefix) {
        CHECK(stage_prefix(f.stage(L"preview-history.bin"),next,prefix));
        WindowsHistoryStore store(file);
        Record got{};
        CHECK(store.read(got)==HistoryStore::Read::ready&&got==old);
        Shell shell{Card{false},nullptr,nullptr,nullptr,&store};
        CHECK(command(shell,u"history save")&&shell.recall(true)&&std::string_view(shell.input())=="pwd");
    }
    {
        WindowsHistoryStore store(file);
        DenyReplace guard(file);
        CHECK(guard.valid()&&!store.write(next));
        Record got{};
        CHECK(store.read(got)==HistoryStore::Read::ready&&got==old);
    }
    Appearance a{Theme::laurisilva,WelcomeChoice::peren}, b{Theme::teide,WelcomeChoice::initial};
    const auto appearance_old=ThemeStore::encode(a), appearance_next=ThemeStore::encode(b);
    {
        WindowsThemeStore store(f.directory);
        CHECK(store.write(appearance_old));
    }
    for(prefix=0;prefix<=ThemeStore::bytes;++prefix) {
        CHECK(stage_prefix(f.stage(L"preview-appearance.bin"),appearance_next,prefix));
        WindowsThemeStore store(f.directory);
        Record got{};
        Appearance loaded{};
        CHECK(store.read(got)==ThemeStore::Read::ready&&got==appearance_old&&ThemeStore::decode(got,loaded));
        CHECK(loaded.theme==a.theme&&loaded.welcome==a.welcome&&loaded.roles==a.roles);
    }
    {
        WindowsThemeStore store(f.directory);
        DenyReplace guard(f.path(L"preview-appearance.bin"));
        CHECK(guard.valid()&&!store.write(appearance_next));
        Record got{};
        CHECK(store.read(got)==ThemeStore::Read::ready&&got==appearance_old);
    }
    CHECK(marker(f));
    std::puts("Windows history/theme: 52 orphan-stage prefixes and two real denied replacements; older history and theme retained, credential marker unchanged.");
    return true;
}
bool run(const Fixture &f) {
    {std::ofstream marker_file(f.path(L"preview-credential.bin"),std::ios::binary);
    marker_file<<"SYNTHETIC-CREDENTIAL-MARKER";marker_file.close();CHECK(marker_file.good());}
    CHECK(settings(f)&&power(f)&&history_theme(f)&&marker(f));
    // Controlled failure must clean its own temp file, never another stage.
    unsigned files=0;
    for(const auto &entry:fs::directory_iterator(f.directory)) {
        const auto path=entry.path();
        bool known=false;
        for(auto name:{L"preview-settings.bin",L"preview-settings-last-good.bin",L"preview-power.bin",
                    L"preview-history.bin",L"preview-appearance.bin",L"preview-credential.bin"})
            if(path==f.path(name)||path==f.stage(name)) known=true;
        CHECK(known);++files;
    }
    CHECK(files==10); // five canonical, five deliberately orphaned stages
    return true;
}
} // namespace

int main() {
    try {
        auto folder=fs::temp_directory_path()/(L"BasaltOS-power-cut-test-"+std::to_wstring(GetCurrentProcessId())+
            L"-"+std::to_wstring(GetTickCount64()));
        if(!fs::create_directory(folder)) return 1;
        Fixture f{folder};
        return run(f)?0:1;
    } catch (const std::exception &error) {
        std::fprintf(stderr,"Fixture I/O: %s\n",error.what());return 1;
    }
}
