#pragma once
#include <array>
#include <cstdint>

namespace basalt {

// 24 kHz, stereo identical, 750 Hz single tone with attack/release.
// 10 ms silence + 120 ms tone + 10 ms silence. No music or recordings.
// Amplitude never exceeds 3% full scale; codec attenuation is additional.
template<class Transport>
bool run_audio_test(Transport &transport, int volume) noexcept {
    if (volume < 1 || volume > 30) return false;
    constexpr int wave[]{0, 639, 1254, 1820, 2316, 2724, 3027, 3213, 3276, 3213, 3027, 2724, 2316, 1820, 1254, 639, 0, -639, -1254, -1820, -2316, -2724, -3027, -3213, -3276, -3213, -3027, -2724, -2316, -1820, -1254, -639};
    constexpr unsigned frames = 120, total = 3360;
    std::array<std::int16_t,frames*2> samples{};
    bool good = transport.begin();
    for (unsigned offset=0;good && offset<total;offset+=frames) {
        for (unsigned i=0;i<frames;++i) {
            const int position=static_cast<int>(offset+i)-240;
            int value=0;
            if (position>=0 && position<2880) {
                const int envelope = position < 240 ? position : position >= 2640 ? 2879-position : 240;
                value=wave[position%32]*volume*envelope/(100*240);
            }
            samples[2*i]=samples[2*i+1]=static_cast<std::int16_t>(value);
        }
        good=transport.send(samples.data(),frames);
    }
    const bool closed=transport.finish();
    return good && closed;
}

} // namespace basalt
