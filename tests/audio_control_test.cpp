#include "basalt/lock_flow.hpp"
#include "basalt/session_ui.hpp"
#include "basalt/audio_test_tone.hpp"
#include <array>
#include <algorithm>
#include <cstdio>
using namespace basalt;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"%d: %s\n",__LINE__,#x); return 1; } } while(false)
static bool verify(const void *, std::u16string_view k) noexcept { return k==u"x"; }
struct Speaker final : AudioControl {
    unsigned calls=0; int level=0; bool successful=true;
    bool play_test(int volume) noexcept override { ++calls;level=volume;return successful; }
};
static void unlock(LockFlow &f) { f.type(u'x');f.press(LockKey::enter); }
static unsigned frame(const LockFlow &f) {
    auto state=session_ui_state(f);std::array<std::uint16_t,240> row{};unsigned hash=17;
    for(int y=84;y<109;++y){render_row(state,y,row.data());for(auto p:row)hash=hash*31+p;}
    return hash;
}
struct Transport {
    unsigned begin_count=0, finish_count=0, frames=0, sends=0;
    bool begin_ok=true, finish_ok=true; unsigned fail_send=0; int maximum=0;
    bool begin() noexcept { ++begin_count; return begin_ok; }
    bool send(const std::int16_t *samples, unsigned n) noexcept {
        ++sends;
        if (fail_send && sends==fail_send) return false;
        for(unsigned i=0;i<n;++i) {
            if(samples[2*i]!=samples[2*i+1]) return false;
            const int v=samples[2*i]; maximum=std::max(maximum,v<0?-v:v);
        }
        frames+=n;return true;
    }
    bool finish() noexcept { ++finish_count;return finish_ok; }
};
int main() {
    Transport t;
    CHECK(!run_audio_test(t,0)&&t.begin_count==0&&t.finish_count==0);
    CHECK(!run_audio_test(t,31)&&t.begin_count==0);
    CHECK(run_audio_test(t,30)&&t.begin_count==1&&t.finish_count==1&&t.frames==3360);
    CHECK(t.maximum>0&&t.maximum<=983);
    Transport fail_begin;fail_begin.begin_ok=false;
    CHECK(!run_audio_test(fail_begin,10)&&fail_begin.finish_count==1&&fail_begin.frames==0);
    Transport fail_write;fail_write.fail_send=3;
    CHECK(!run_audio_test(fail_write,10)&&fail_write.finish_count==1&&fail_write.sends==3);
    Transport fail_close;fail_close.finish_ok=false;
    CHECK(!run_audio_test(fail_close,10)&&fail_close.finish_count==1);
    Speaker speaker; AuxiliaryControls controls{nullptr,&speaker}; LockFlow f(verify,nullptr,{},true); f.set_auxiliary(controls);
    CHECK(!f.press(LockKey::commands)&&speaker.calls==0);
    unlock(f);CHECK(f.press(LockKey::commands)&&f.press(LockKey::up));
    CHECK(f.screen()==LockScreen::quick_settings&&speaker.volume()==10&&speaker.calls==0);
    const auto initial=frame(f);
    CHECK(f.press(LockKey::left)&&speaker.volume()==0&&frame(f)!=initial);
    CHECK(!f.press(LockKey::left)&&!f.press(LockKey::enter)&&speaker.calls==0);
    CHECK(f.press(LockKey::right)&&f.press(LockKey::right)&&f.press(LockKey::right)&&speaker.volume()==30);
    CHECK(!f.press(LockKey::right)&&speaker.calls==0);
    CHECK(f.press(LockKey::enter)&&speaker.calls==1&&speaker.level==30);
    CHECK(f.hardware_capabilities().state(HardwareCapability::audio)==CapabilityState::simulated);
    const auto good=frame(f);speaker.successful=false;
    CHECK(f.press(LockKey::enter)&&speaker.calls==2&&frame(f)!=good);
    CHECK(f.hardware_capabilities().state(HardwareCapability::audio)==CapabilityState::failed);
    CHECK(!f.press(LockKey::enter)&&speaker.calls==2);
    CHECK(f.press(LockKey::escape)&&f.screen()==LockScreen::menu&&speaker.calls==2);
    CHECK(f.press(LockKey::commands)&&f.press(LockKey::up)&&speaker.volume()==10);
    f.power_off();CHECK(speaker.calls==2);
    static_assert(sizeof(LockFlow)<12288);static_assert(sizeof(UiState)<=360);
    std::printf("LockFlow=%zu UiState=%zu\n",sizeof(LockFlow),sizeof(UiState));
}
