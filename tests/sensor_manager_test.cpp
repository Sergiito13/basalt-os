#include "basalt/sensor_manager.hpp"
#include <cstdio>
using namespace basalt;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"%d: %s\n",__LINE__,#x); return 1; } } while(false)

struct Provider final : MotionProvider {
    unsigned starts=0, reads=0, stops=0;
    MotionRead result=MotionRead::sample;
    bool start_ok=true, stop_ok=true, synthetic=true;
    MotionSample next{{0,0,1000},{0,10,-10}};
    bool begin() noexcept override { ++starts; return start_ok; }
    MotionRead read(MotionSample &out) noexcept override { ++reads; out=next; return result; }
    bool stop() noexcept override { ++stops; return stop_ok; }
    bool simulated() const noexcept override { return synthetic; }
};

int main() {
    const std::uint8_t raw[]{0,32,0,224,0,0,0,64,0,192,0,0};
    const auto sample=decode_motion(raw);
    CHECK(sample.accel_mg[0]==1000 && sample.accel_mg[1]==-1000);
    CHECK(sample.gyro_mdps[0]==250000 && sample.gyro_mdps[1]==-250000);
    const auto flat=motion_tilt({{0,0,1000},{}});
    CHECK(flat.valid && flat.roll==0 && flat.pitch==0);
    CHECK(!motion_tilt({{0,0,0},{}}).valid);
    CHECK(!motion_tilt({{0,0,2000},{}}).valid);
    const auto tilted=motion_tilt({{0,1000,0},{}});
    CHECK(tilted.valid && tilted.roll==90);
    Provider p; SensorManager m(p);
    m.open(); CHECK(p.starts==0 && !m.poll(0) && !m.sample());
    CHECK(m.toggle(0) && p.starts==1 && m.status()==SensorStatus::starting);
    CHECK(m.poll(0) && m.sample() && p.reads==1 && m.status()==SensorStatus::live);
    CHECK(!m.poll(100) && p.reads==1);
    CHECK(m.poll(250) && p.reads==2);
    CHECK(m.toggle(251) && p.stops==1 && !m.sample() && m.status()==SensorStatus::idle);
    p.result=MotionRead::failed; CHECK(m.toggle(1000) && m.poll(1000) && m.status()==SensorStatus::failed && !m.sample() && p.stops==2);
    p.result=MotionRead::pending; CHECK(m.toggle(2000) && !m.poll(2000) && !m.sample());
    CHECK(m.poll(32000) && m.status()==SensorStatus::idle && p.stops==3);
    CHECK(m.toggle(40000) && m.poll(39999) && m.status()==SensorStatus::failed && !m.sample());
    CHECK(m.toggle(50000)); m.close(); CHECK(p.stops==5 && !m.sample() && !m.poll(51000));
    p.start_ok=false; CHECK(m.toggle(60000) && m.status()==SensorStatus::failed && p.stops==6);
    p.start_ok=true; p.stop_ok=false; CHECK(m.toggle(70000)); m.close();
    CHECK(m.status()==SensorStatus::failed && !m.sample());
    // Retry cleanup before any subsequent admission.
    CHECK(m.toggle(80000) && m.status()==SensorStatus::failed && p.starts==7);
    p.stop_ok=true; CHECK(m.toggle(90000) && m.status()==SensorStatus::starting);
    m.close();
    p.result=MotionRead::sample; p.next.accel_mg[0]=4001;
    CHECK(m.toggle(100000)&&m.poll(100000)&&m.status()==SensorStatus::failed&&!m.sample()&&!m.tilt().valid);
}
