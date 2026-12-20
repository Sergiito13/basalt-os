#include "preview_state.hpp"
#include "sim_card.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>

using namespace basalt;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #x); return 1; } } while (false)

struct Store final : ThemeStore {
    Record disk{};
    unsigned reads=0, writes=0, erases=0;
    bool exists=false, fail=false;
    Read read(Record &out) noexcept override {
        ++reads; out=disk;
        return fail ? Read::io : exists ? Read::ready : Read::missing;
    }
    bool write(const Record &record) noexcept override {
        ++writes;
        if(fail) return false;
        disk=record; exists=true;
        return true;
    }
    bool erase() noexcept override { ++erases; if(fail) return false; exists=false; disk={}; return true; }
};

struct Network final : NetworkDiagnostics {
    unsigned reads=0, traffic=0;
    const char* label() const noexcept override { return "Solo estado local"; }
    bool ipv4(NetworkInfo &) noexcept override { ++reads; return false; }
    bool interfaces(Visit, void *) noexcept override { ++reads; return false; }
    PingStart start_ping(IPv4, std::uint16_t) noexcept override { ++traffic; return PingStart::error; }
    PingReply poll_ping() noexcept override { ++traffic; return {}; }
};
struct Ssh final : SshClient {
    unsigned starts=0;
    SshStart start(const SshTarget &) noexcept override { ++starts; return SshStart::error; }
    SshState poll() noexcept override { return SshState::closed; }
    void cancel() noexcept override {}
};

static double brightness(std::uint32_t color) {
    const auto linear = [](unsigned value) {
        const double s = value / 255.0;
        return s <= 0.04045 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
    };
    return linear((color>>16)&255)*0.2126 + linear((color>>8)&255)*0.7152 + linear(color&255)*0.0722;
}
static std::uint16_t ink(std::uint32_t c) {
    return rgb565((c>>16)&255,(c>>8)&255,c&255);
}
static double contrast(std::uint16_t raw, std::uint16_t back=0) {
    const auto lit=brightness(preview::preview_rgb(raw));
    const auto bg=brightness(preview::preview_rgb(back));
    return (lit+0.05)/(bg+0.05);
}
static bool contains(const UiState &state, int x, int w, int y, int h, std::uint16_t color) {
    std::array<std::uint16_t,screen_width> row{};
    for(int sy=y;sy<y+h;++sy) {
        render_row(state,sy,row.data());
        if (std::find(row.begin()+x, row.begin()+x+w,color)!=row.begin()+x+w) return true;
    }
    return false;
}

int main() {
    static_assert(sizeof(Appearance) <= 8 && sizeof(Shell) < 6144 && sizeof(LockFlow) < 12288);
    Store store;
    Network net;
    Ssh ssh;
    preview::SimCard card;
    LockFlow flow([](const void*,std::u16string_view pin) noexcept{return pin==u"qa";},
                  nullptr,Card{card},true,&net,&ssh);
    flow.set_theme_store(&store);
    static unsigned reboots=0;
    flow.set_rebooter([]() noexcept { ++reboots; });
    auto key=[&](LockKey k){return flow.press(k);};
    auto type=[&](std::u16string_view s){for(auto ch:s) if(!flow.type(ch)) return false; return true;};
    auto run=[&](std::u16string_view s){return type(s) && key(LockKey::enter);};
    auto line=[&](){return std::string_view(flow.shell().lines()[0].value.data());};
    auto open=[&](){return run(u"qa") && key(LockKey::enter);};
    CHECK(open() && store.reads==0 && store.writes==0 && store.erases==0);
    CHECK(contains(preview::ui_state(flow), 0, 144, 40, 58, welcome_ink));
    CHECK(run(u"tajinaste cargar") && line()=="No hay preferencias guardadas");
    const auto counts = store.reads;
    for(unsigned i=0;i<6;++i) {
        const auto name=theme_names[i];
        std::u16string command=u"tajinaste ";
        command.append(name.begin(),name.end());
        CHECK(run(command) && static_cast<unsigned>(flow.appearance().theme)==i);
        const auto &a=flow.appearance();
        const auto prompt=ink(tone_rgb(a,Tone::prompt));
        const auto text=ink(tone_rgb(a,Tone::text));
        const auto result=ink(tone_rgb(a,Tone::result));
        const auto error=ink(tone_rgb(a,Tone::error));
        const auto art=ink(tone_rgb(a,Tone::art));
        for(auto c:{prompt,text,result,error,art}) CHECK(contrast(c)>=4.5);
        CHECK(contrast(text,rgb565(41,27,16))>=4.5 && contrast(text,rgb565(13,19,40))>=4.5);
        CHECK(run(u"version"));
        CHECK(contains(preview::ui_state(flow),8,19,104,8,prompt));
        CHECK(contains(preview::ui_state(flow),10,34,47,7,result));
        CHECK(run(u"version x") && contains(preview::ui_state(flow),10,185,47,7,error));
        CHECK(run(u"tajinaste arte peren") &&
              contains(preview::ui_state(flow),33,167,20,76,art));
        CHECK(run(u"tajinaste arte teide") &&
              contains(preview::ui_state(flow),0,146,40,58,welcome_ink));
    }
    CHECK(run(u"tajinaste aliseo") && run(u"tajinaste color texto ceniza") &&
          run(u"tajinaste color error teide") && run(u"tajinaste arte peren"));
    CHECK(store.reads==counts && !store.writes && !store.erases);
    const auto &a=flow.appearance();
    CHECK(a.source(Tone::text)==5 && a.source(Tone::error)==1 && a.welcome==WelcomeChoice::peren);
    CHECK(run(u"tajinaste guardar") && store.writes==1 && store.exists);
    const auto valid=store.disk;
    CHECK(run(u"tajinaste restaurar") && a.theme==Theme::basalto && a.source(Tone::text)==0);
    store.disk[7]=85;
    CHECK(run(u"tajinaste cargar") && line()=="Preferencias no validas" && a.theme==Theme::basalto);
    store.disk=valid;
    store.disk.back() ^= 1;
    CHECK(run(u"tajinaste cargar") && a.theme==Theme::basalto && line()=="Preferencias no validas");
    store.disk=valid;
    CHECK(run(u"tajinaste cargar") && a.theme==Theme::aliseo && a.source(Tone::text)==5);
    CHECK(run(u"tajinaste borrar") && !store.exists && store.erases==1 && a.theme==Theme::aliseo);

    CHECK(run(u"touch /sd/demo.txt"));
    CHECK(run(u"edit /sd/demo.txt") && type(u"Demo"));
    auto ui=preview::ui_state(flow);
    CHECK(contains(ui,33,24,36,7,ink(tone_rgb(a,Tone::text))));
    CHECK(contains(ui,224,6,21,7,ink(tone_rgb(a,Tone::prompt))));
    CHECK(key(LockKey::escape) && key(LockKey::escape));
    CHECK(run(u"alias hogar pwd") && type(u"hog") && key(LockKey::tab) &&
          std::string_view(flow.shell().input())=="hogar " && key(LockKey::enter) && line()=="/");
    CHECK(run(u"alias lectura cat") && run(u"lectura /sd/readme.txt") && line()=="Basalt OS");
    CHECK(run(u"lectura /sd/readme.txt | wc -l") && flow.shell().output()==ShellOutput::error);
    CHECK(run(u"cat /sd/readme.txt | lectura") && flow.shell().output()==ShellOutput::error);
    for(auto bad:{u"alias aux rm",u"alias aux rename",u"alias aux ssh",u"alias aux ping",
                  u"alias aux reboot",u"alias aux caldera",u"alias teide pwd",u"alias si pwd",
                  u"alias aux hogar",u"alias casilla \"pwd | echo\""})
        CHECK(run(bad) && flow.shell().output()==ShellOutput::error);
    CHECK(!net.traffic && !ssh.starts && !reboots);
    CHECK(run(u"aliseo") && net.reads==1 && !net.traffic);
    CHECK(run(u"set q \"rm /sd/readme.txt | ping\"") && flow.shell().history_size() > 0 &&
          std::string_view(flow.shell().submitted())=="set [privado]");
    CHECK(run(u"echo $q") && line()=="rm /sd/readme.txt | ping");
    CHECK(run(u"$q") && flow.shell().output()==ShellOutput::unknown);
    CHECK(run(u"set verdad si") && run(u"rm /sd/demo.txt") && flow.shell().confirming_remove());
    CHECK(run(u"echo $verdad") && !flow.shell().confirming_remove() && line()=="Borrado cancelado");
    Card::Info info{};
    CHECK(card.stat("/sd/demo.txt",info)==Card::Error::none && !net.traffic && !ssh.starts && !reboots);
    CHECK(run(u"reboot") && flow.shell().confirming_poweroff() && run(u"$verdad") && !reboots);
    CHECK(run(u"set q2 $q") && run(u"echo $q2") && line()=="$q");
    CHECK(run(u"set q3 1234567890123456789012345") && flow.shell().output()==ShellOutput::error);
    CHECK(run(u"set q3 uno") && run(u"set q4 dos") && flow.shell().output()==ShellOutput::error);
    CHECK(run(u"alias ax pwd") && run(u"alias ay pwd") && run(u"alias az pwd") && run(u"alias aw pwd"));
    CHECK(run(u"alias extra pwd") && flow.shell().output()==ShellOutput::error);
    CHECK(run(u"lock") && open() && run(u"hogar") && flow.shell().output()==ShellOutput::unknown);
    CHECK(run(u"echo $q") && line()=="Variable no encontrada" && a.theme==Theme::aliseo);
    std::printf("Appearance=%zu Shell=%zu LockFlow=%zu\n",sizeof(Appearance),sizeof(Shell),sizeof(LockFlow));
}
