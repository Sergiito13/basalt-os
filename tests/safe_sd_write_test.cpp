#include "basalt/lock_flow.hpp"
#include "basalt/session_ui.hpp"
#include "basalt/sd_publish.hpp"
#include "basalt/sd_capability.hpp"
#include "sim_card.hpp"

#include <array>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

using namespace basalt;
using E = Card::Error;
using K = LockKey;
using Kind = Card::CopyKind;
using Number = Card::CopyNumber;
using Scope = Card::WriteScope;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #x); return 1; } } while (false)

// RAM-only backing; this adapter gives the real core/UI the same one-shot
// authorization and new-file interface as the device, without a host path.
struct Controlled final : Card::Provider {
    preview::SimCard volume;
    bool armed = false;
    mutable SdWritePermit permit;
    std::uint64_t now=0;
    std::uint32_t generation=1;
    bool fail = false, fail_rename = false;
    unsigned creates = 0, renames = 0;
    bool mounted() const noexcept override { return volume.mounted(); }
    Card::StorageState storage_state() const noexcept override { return volume.storage_state(); }
    E stat(const char *p, Card::Info &i) const noexcept override { return volume.stat(p,i); }
    E list(const char *p, Card::Visit v, void *ctx) const noexcept override { return volume.list(p,v,ctx); }
    E read(const char *p, std::uint64_t o, char *out, std::size_t n, std::size_t &count) const noexcept override { return volume.read(p,o,out,n,count); }
    E space(Card::Space &s) const noexcept override { return volume.space(s); }
    bool safe_write_supported() const noexcept override { return true; }
    bool safe_write_armed(Scope scope=Scope::any) const noexcept override { return armed && mounted() && permit.valid(scope,now,generation); }
    E arm_safe_write(Scope scope) noexcept override { armed = mounted() && permit.arm(scope,now,generation); return armed ? E::none : E::read_only; }
    void disarm_safe_write() noexcept override { armed = false; permit.revoke(); }
    E bind_safe_write(Scope scope,const Card::Path &path) noexcept override {
        return permit.bind(scope,path,now,generation) ? E::none : E::read_only;
    }
    E eject() noexcept override { disarm_safe_write(); return volume.eject(); }
    E reconnect() noexcept override { disarm_safe_write(); return volume.reconnect(); }
    E mutate(Card::Write op, const char *, const char *to) noexcept override {
        const bool ok = permit.consume(op==Card::Write::mkdir ? Scope::mkdir : op==Card::Write::touch ? Scope::touch : Scope::any,now,generation,to); disarm_safe_write();
        if (!ok || (op != Card::Write::mkdir && op != Card::Write::touch)) return E::read_only;
        return volume.mutate(op,"",to);
    }
    E create_verified(const char *p, std::string_view text) noexcept {
        ++creates;
        const auto created = volume.mutate(Card::Write::touch,"",p);
        if (created != E::none) return created;
        if (fail) return E::write_io; // partial temp remains on failure
        return volume.replace_text(p,text);
    }
    E rename_new(const char *from, const char *to) noexcept {
        ++renames;
        if (fail_rename) return E::write_io;
        return volume.mutate(Card::Write::move,from,to);
    }
    E save_new_text(Kind k, std::string_view text, Number &n) noexcept override {
        n = 0;
        const bool ok = safe_write_armed(Card::copy_scope(k)); disarm_safe_write();
        return ok ? publish_new_text(*this,k,text,n) : E::read_only;
    }
};

static bool run(LockFlow &f,std::u16string_view text) {
    for (auto c:text) if (!f.type(c)) return false;
    return f.press(K::enter);
}
static bool exists(Controlled &p,const char *path,std::uint64_t bytes,bool directory=false) {
    Card::Info i{}; return p.stat(path,i)==E::none && i.bytes==bytes && i.directory==directory;
}
static bool nofile(Controlled &p,const char *path) {
    Card::Info i{}; return p.stat(path,i)==E::absent;
}
static bool arm_from_terminal(LockFlow &f, Scope scope=Scope::mkdir) {
    if (!run(f,u"monitor") || !f.press(K::down) || !f.press(K::commands)) return false;
    for (unsigned i=0; f.storage().scope()!=scope && i<4; ++i) if (!f.press(K::right)) return false;
    if (f.storage().scope()!=scope || !f.storage().active() || !f.press(K::clear) || !f.storage().arming() || f.storage().write_armed()) return false;
    if (!f.press(K::clear) || !f.storage().write_armed()) return false;
    return f.press(K::escape) && f.press(K::escape) && f.screen()==LockScreen::terminal;
}

// No filesystem access. Covers the same byte verification protocol as ADV.
struct FileIo {
    enum class Fault { none, create, short_write, sync, close_write, open_read, corrupt, extra, close_read };
    Fault fault=Fault::none;
    std::array<char,Card::editor_limit+1> data{};
    std::size_t length=0, offset=0;
    unsigned writes=0, syncs=0, closes=0, read_opens=0;
    int open_exclusive(const char *, E &error) noexcept {
        if (fault==Fault::create) { error=E::exists; return -1; }
        error=E::none; return 3;
    }
    std::ptrdiff_t write(int fd,const char *in,std::size_t n) noexcept {
        if (fd!=3) return -1;
        ++writes; length=fault==Fault::short_write ? n-1 : n;
        std::memcpy(data.data(),in,length);
        return static_cast<std::ptrdiff_t>(length);
    }
    bool sync(int fd) noexcept { ++syncs; return fd==3 && fault!=Fault::sync; }
    bool close(int fd) noexcept {
        ++closes;
        return (fd==3 && fault!=Fault::close_write) || (fd==4 && fault!=Fault::close_read);
    }
    int open_read(const char *) noexcept {
        ++read_opens;
        if (fault==Fault::open_read) return -1;
        if (fault==Fault::corrupt) data[0]^=1;
        if (fault==Fault::extra) data[length++]='!';
        return 4;
    }
    std::ptrdiff_t read(int fd,char *out,std::size_t n) noexcept {
        if (fd!=4) return -1;
        n=std::min(n,length-offset);
        std::memcpy(out,data.data()+offset,n);
        offset+=n; return static_cast<std::ptrdiff_t>(n);
    }
};

struct QuickSettings final : SettingsStore {
    Read read(Record &out) noexcept override {
        SettingsValues values{}; values.quick_lock=true;
        out=encode(values); return Read::ready;
    }
    bool write(const Record &) noexcept override { return false; }
};

// Same RGB565 renderer used by native preview and ADV. Optional PPM files
// contain only this synthetic UI, never the physical device or host data.
static bool capture(const LockFlow &f,const char *folder,const char *name) {
    auto state=session_ui_state(f);
    state.terminal=&f.shell();
    state.monitor=&f.monitor();
    state.editor=&f.editor();
    state.physical_keyboard=true;
    std::FILE *image=nullptr;
    if (folder) {
        const auto path=std::string(folder)+"/"+name+".ppm";
        image=std::fopen(path.c_str(),"wb");
        if (!image) return false;
        std::fprintf(image,"P6\n%d %d\n255\n",screen_width,screen_height);
    }
    bool ok=true;
    unsigned lit_pixels=0;
    std::array<std::uint16_t,screen_width+2> row{};
    for (int y=0;y<screen_height;++y) {
        row.front()=row.back()=0x5a5a;
        render_row(state,y,row.data()+1);
        if (row.front()!=0x5a5a || row.back()!=0x5a5a) { ok=false; break; }
        for (int x=1;x<=screen_width;++x) lit_pixels+=row[x]!=0;
        if (image) for (int x=1;x<=screen_width;++x) {
            const auto v=row[x];
            const unsigned char rgb[]{static_cast<unsigned char>(((v>>11)&31)*255/31),
                                      static_cast<unsigned char>(((v>>5)&63)*255/63),
                                      static_cast<unsigned char>((v&31)*255/31)};
            if (std::fwrite(rgb,1,3,image)!=3) ok=false;
        }
    }
    if (image && std::fclose(image)!=0) ok=false;
    return ok && lit_pixels>300;
}

int main(int argc,char **argv) {
    const char *capture_dir=argc==2 ? argv[1] : nullptr;
    // All failures after exclusive create close their descriptor and never
    // proceed to verification unless the full write, sync and close succeeded.
    using Fault=FileIo::Fault;
    for (auto fault:{Fault::none,Fault::create,Fault::short_write,Fault::sync,Fault::close_write,
                     Fault::open_read,Fault::corrupt,Fault::extra,Fault::close_read}) {
        FileIo io; io.fault=fault;
        const auto result=create_verified_exclusive(io,"/sd/NOTE0001.TMP","hello");
        CHECK(result==(fault==Fault::none ? E::none : fault==Fault::create ? E::exists : E::write_io));
        if (fault==Fault::create) CHECK(!io.writes && !io.closes && !io.read_opens);
        else if (fault==Fault::short_write || fault==Fault::sync || fault==Fault::close_write)
            CHECK(io.closes==1 && !io.read_opens);
        else CHECK(io.read_opens==1 && io.closes==(fault==Fault::open_read ? 1u : 2u));
    }
    {
        FileIo empty;
        CHECK(create_verified_exclusive(empty,"/sd/x",{})==E::none && !empty.writes && empty.syncs==1 && empty.closes==2);
    }
    Controlled provider;
    Card card{provider};
    Number n=999;
    CHECK(!card.safe_write_armed() && card.save_new_text(Kind::note,"abc",n)==E::read_only && n==0);
    CHECK(std::string_view(Card::copy_path(Kind::edit,1).data())=="/sd/EDIT0001.TXT");
    // No overwrite, including collision with case-insensitive FAT names in simulation.
    CHECK(provider.volume.mutate(Card::Write::touch,"","/sd/note0001.txt")==E::none);
    CHECK(provider.volume.replace_text("/sd/note0001.txt","original")==E::none);
    CHECK(provider.arm_safe_write(Scope::note)==E::none);
    CHECK(card.save_new_text(Kind::note,"hello",n)==E::none && n==2 && !card.safe_write_armed());
    CHECK(exists(provider,"/sd/note0001.txt",8) && exists(provider,"/sd/NOTE0002.TXT",5));
    CHECK(nofile(provider,"/sd/NOTE0002.TMP"));
    const auto prior_renames=provider.renames;
    CHECK(provider.arm_safe_write(Scope::note)==E::none);
    provider.fail=true;
    CHECK(card.save_new_text(Kind::note,"partial",n)==E::write_io && n==0);
    CHECK(exists(provider,"/sd/NOTE0003.TMP",0) && nofile(provider,"/sd/NOTE0003.TXT") && provider.renames==prior_renames);
    provider.fail=false;
    CHECK(provider.arm_safe_write(Scope::note)==E::none);
    CHECK(card.save_new_text(Kind::note,"next",n)==E::none && n==4);
    provider.fail_rename=true;
    CHECK(provider.arm_safe_write(Scope::note)==E::none);
    CHECK(card.save_new_text(Kind::note,"copy",n)==E::write_io && n==0 && exists(provider,"/sd/NOTE0005.TMP",4) && nofile(provider,"/sd/NOTE0005.TXT"));
    provider.fail_rename=false;

    // Expiration, rollback, mismatch and observed new generation reject and consume.
    SdWritePermit permit;
    CHECK(!permit.arm(Scope::any,0,1));
    CHECK(permit.arm(Scope::note,100,1) && permit.valid(Scope::note,30099,1));
    CHECK(!permit.consume(Scope::note,30100,1));
    CHECK(permit.arm(Scope::note,100,1) && !permit.consume(Scope::report,101,1));
    CHECK(!permit.valid(Scope::note,101,1));
    CHECK(permit.arm(Scope::note,100,1) && !permit.consume(Scope::note,101,2));
    CHECK(permit.arm(Scope::note,100,1) && !permit.consume(Scope::note,99,1));
    Card::Path target{}; std::strcpy(target.data(),"/sd/only");
    CHECK(permit.arm(Scope::touch,100,1) && !permit.consume(Scope::touch,101,1,"/sd/only"));
    CHECK(permit.arm(Scope::touch,100,1) && permit.bind(Scope::touch,target,101,1) &&
          !permit.consume(Scope::touch,102,1,"/sd/wrong"));
    CHECK(permit.arm(Scope::touch,100,1) && permit.bind(Scope::touch,target,101,1) &&
          permit.consume(Scope::touch,102,1,"/sd/only"));
    SdWalkBudget walk(0);
    for (unsigned i=0;i<SdWalkBudget::entries;++i) CHECK(walk.examine(0)); // includes invisible entries
    CHECK(!walk.examine(0));
    CHECK(!SdWalkBudget(0).examine(SdWalkBudget::time_ms));
    SdBatchBudget batch; batch.begin(100);
    for (unsigned i=0;i<SdBatchBudget::calls;++i) CHECK(batch.step(101));
    CHECK(!batch.step(101));
    batch.begin(101); CHECK(batch.step(102) && !batch.step(3101));
    CHECK(provider.arm_safe_write(Scope::note)==E::none);
    provider.now+=SdWritePermit::lifetime_ms;
    CHECK(card.save_new_text(Kind::note,"late",n)==E::read_only && !provider.armed);
    CHECK(provider.arm_safe_write(Scope::note)==E::none);
    ++provider.generation;
    CHECK(card.save_new_text(Kind::note,"other",n)==E::read_only && !provider.armed);
    // Actual session entry, not a bypass of authenticated UI.
    Controlled ui;
    LockFlow f([](const void*,std::u16string_view pin) noexcept{return pin==u"qa";},nullptr,Card{ui},false);
    QuickSettings settings; f.load_settings(settings);
    CHECK(!f.press(K::clear) && !ui.armed);
    CHECK(run(f,u"qa") && f.press(K::enter) && f.screen()==LockScreen::terminal);
    CHECK(run(f,u"mkdir /sd/cosas") && nofile(ui,"/sd/cosas"));
    CHECK(run(f,u"monitor") && f.press(K::down) && f.press(K::commands));
    CHECK(capture(f,capture_dir,"sd-01-readonly"));
    CHECK(f.press(K::clear) && f.storage().arming() && !ui.armed);
    CHECK(capture(f,capture_dir,"sd-02-confirm"));
    CHECK(f.press(K::clear) && ui.armed);
    CHECK(capture(f,capture_dir,"sd-03-armed"));
    CHECK(f.press(K::clear) && !ui.armed);
    CHECK(f.press(K::escape) && f.press(K::escape) && !ui.armed);
    CHECK(arm_from_terminal(f));
    CHECK(run(f,u"mkdir /sd/") && !ui.armed);
    CHECK(arm_from_terminal(f,Scope::note));
    CHECK(run(f,u"mkdir /sd/cosas") && nofile(ui,"/sd/cosas") && !ui.armed);
    CHECK(arm_from_terminal(f));
    ui.now+=SdWritePermit::lifetime_ms;
    CHECK(run(f,u"mkdir /sd/cosas") && nofile(ui,"/sd/cosas") && !ui.armed);
    CHECK(arm_from_terminal(f));
    CHECK(run(f,u"mkdir /sd/cosas") && f.shell().confirming_create() && nofile(ui,"/sd/cosas"));
    CHECK(capture(f,capture_dir,"sd-08-path-confirmation"));
    ui.now+=SdWritePermit::lifetime_ms;
    CHECK(run(f,u"si") && nofile(ui,"/sd/cosas") && !ui.armed);
    CHECK(arm_from_terminal(f) && run(f,u"mkdir /sd/cosas") && f.shell().confirming_create());
    CHECK(f.press(K::escape) && !ui.armed && nofile(ui,"/sd/cosas"));
    CHECK(arm_from_terminal(f) && run(f,u"mkdir /sd/cosas") && f.shell().confirming_create());
    CHECK(f.press(K::help) && !f.shell().confirming_create() && !ui.armed);
    CHECK(run(f,u"mkdir /sd/other") && !f.shell().confirming_create() && nofile(ui,"/sd/other"));
    CHECK(arm_from_terminal(f) && run(f,u"mkdir /sd/other | wc -l") && !ui.armed);
    CHECK(arm_from_terminal(f) && run(f,u"mkdir /sd/cosas") && f.shell().confirming_create());
    ++ui.generation;
    CHECK(run(f,u"si") && nofile(ui,"/sd/cosas") && !ui.armed);
    CHECK(arm_from_terminal(f) && run(f,u"mkdir /sd/cosas") && f.shell().confirming_create());
    CHECK(f.press(K::quick_lock) && !f.shell().confirming_create() && !ui.armed);
    CHECK(run(f,u"qa") && f.screen()==LockScreen::terminal);
    CHECK(arm_from_terminal(f) && run(f,u"mkdir /sd/cosas") && f.shell().confirming_create());
    CHECK(run(f,u"si") && exists(ui,"/sd/cosas",0,true) && !ui.armed);
    CHECK(run(f,u"touch /sd/cosas/nuevo.txt") && nofile(ui,"/sd/cosas/nuevo.txt"));
    CHECK(arm_from_terminal(f,Scope::touch));
    CHECK(run(f,u"touch /sd/cosas/nuevo.txt") && f.shell().confirming_create() && nofile(ui,"/sd/cosas/nuevo.txt"));
    CHECK(run(f,u"si") && exists(ui,"/sd/cosas/nuevo.txt",0));
    CHECK(arm_from_terminal(f,Scope::note));
    CHECK(run(f,u"note hola") && exists(ui,"/sd/NOTE0001.TXT",5) && !ui.armed);
    CHECK(arm_from_terminal(f,Scope::mkdir));
    CHECK(run(f,u"edit /sd/cosas/nuevo.txt") && f.screen()==LockScreen::editor);
    CHECK(f.type(u'A') && f.press(K::commands) && f.editor().mode()==TextEditor::Mode::confirm_save);
    CHECK(capture(f,capture_dir,"sd-04-confirm-copy"));
    CHECK(f.press(K::enter) && !f.editor().dirty() && std::string_view(f.editor().path())=="/sd/EDIT0001.TXT");
    CHECK(exists(ui,"/sd/cosas/nuevo.txt",0) && exists(ui,"/sd/EDIT0001.TXT",1) && !ui.armed);
    CHECK(capture(f,capture_dir,"sd-05-saved-copy"));
    CHECK(f.press(K::escape) && f.screen()==LockScreen::terminal);
    // A dirty draft can be intentionally saved after relock on the same
    // observed medium; an old confirmation itself cannot survive the lock.
    CHECK(run(f,u"edit /sd/cosas/nuevo.txt") && f.type(u'B') && f.press(K::commands));
    CHECK(!ui.armed && f.editor().mode()==TextEditor::Mode::confirm_save);
    CHECK(f.press(K::quick_lock) && f.screen()==LockScreen::lock && !ui.armed);
    CHECK(run(f,u"qa") && f.screen()==LockScreen::editor && f.editor().dirty() &&
          f.editor().mode()==TextEditor::Mode::edit && nofile(ui,"/sd/EDIT0002.TXT"));
    CHECK(f.press(K::commands) && f.press(K::enter) && !ui.armed && !f.editor().dirty());
    CHECK(exists(ui,"/sd/cosas/nuevo.txt",0) && exists(ui,"/sd/EDIT0002.TXT",1));
    CHECK(f.press(K::escape) && f.screen()==LockScreen::terminal);
    CHECK(run(f,u"edit /sd/cosas/nuevo.txt") && f.type(u'C') && f.press(K::commands));
    f.storage_changed(false);
    CHECK(f.press(K::commands) && f.editor().dirty() && !ui.armed && nofile(ui,"/sd/EDIT0003.TXT"));
    CHECK(!f.press(K::escape) || f.editor().mode()==TextEditor::Mode::confirm_exit);
    CHECK(f.press(K::escape) && f.screen()==LockScreen::terminal);
    CHECK(arm_from_terminal(f,Scope::report));
    CHECK(run(f,u"monitor") && f.press(K::help) && f.monitor().report_open());
    CHECK(f.press(K::commands) && !ui.armed && f.storage().report_number()==1);
    Card::Info info{};
    CHECK(ui.stat("/sd/DIAG0001.TXT",info)==E::none && info.bytes>0);
    CHECK(capture(f,capture_dir,"sd-06-exported-report"));
    CHECK(f.press(K::escape) && f.press(K::escape));
    CHECK(arm_from_terminal(f,Scope::report));
    CHECK(run(f,u"monitor") && f.press(K::help));
    ui.fail=true;
    CHECK(f.press(K::commands) && f.storage().report_attempted() && f.storage().report_number()==0);
    f.storage_changed(false);
    CHECK(f.storage().report_attempted() && f.storage().report_number()==0);
    CHECK(capture(f,capture_dir,"sd-07-report-error"));
    ui.fail=false;
    CHECK(f.press(K::escape) && f.press(K::escape));
    CHECK(arm_from_terminal(f));
    f.storage_changed(false);
    CHECK(!ui.armed);
    CHECK(arm_from_terminal(f));
    CHECK(run(f,u"lock") && f.screen()==LockScreen::lock && !ui.armed);
    CHECK(run(f,u"qa") && f.press(K::enter));
    CHECK(arm_from_terminal(f));
    CHECK(run(f,u"rm /sd/readme.txt"));
    CHECK(ui.stat("/sd/readme.txt",info)==E::none && !ui.armed);
    CHECK(sizeof(LockFlow)<12288 && sizeof(StorageManager)<=64);
    std::printf("Safe one-shot writes: tested authenticated UI, retained source, exclusive files and partial failures. LockFlow=%zu StorageManager=%zu\n",sizeof(LockFlow),sizeof(StorageManager));
    return 0;
}
