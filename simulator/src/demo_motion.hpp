#pragma once
#include "basalt/sensor_manager.hpp"
namespace basalt::preview {
class DemoMotion final : public MotionProvider {
public:
    bool begin() noexcept override { index_=0; active_=true; return true; }
    MotionRead read(MotionSample &out) noexcept override {
        if (!active_) return MotionRead::failed;
        constexpr MotionSample examples[]{
          {{0,0,1000},{0,0,0}},{{170,340,925},{15000,-10000,5000}},
          {{-240,520,820},{-21000,12000,0}},{{0,1500,800},{25000,0,18000}}
        };
        out=examples[index_++ % 4]; return MotionRead::sample;
    }
    bool stop() noexcept override { active_=false; return true; }
    bool simulated() const noexcept override { return true; }
private:
    unsigned index_=0;
    bool active_=false;
};
}
