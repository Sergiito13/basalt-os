#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

namespace basalt {

struct MotionSample {
    std::array<std::int32_t,3> accel_mg{}, gyro_mdps{};
};
// BMI270 little-endian 16-bit samples, acceleration +/-4g and gyro +/-500 deg/s.
inline MotionSample decode_motion(const std::uint8_t (&data)[12]) noexcept {
    MotionSample sample{};
    const auto signed_word = [&](unsigned pos) noexcept -> std::int32_t {
        const std::int32_t word = data[pos] | (std::int32_t(data[pos+1]) << 8);
        return word >= 32768 ? word - 65536 : word;
    };
    for (unsigned i=0;i<3;++i) {
        sample.accel_mg[i] = signed_word(i*2)*4000/32768;
        sample.gyro_mdps[i] = static_cast<std::int32_t>(std::int64_t(signed_word(6+i*2))*500000/32768);
    }
    return sample;
}
struct MotionTilt { bool valid=false; int roll=0, pitch=0; };
inline MotionTilt motion_tilt(const MotionSample &s) noexcept {
    const double x=s.accel_mg[0], y=s.accel_mg[1], z=s.accel_mg[2];
    const double norm=x*x+y*y+z*z;
    // Near gravity magnitude only; even this cannot exclude dynamic acceleration.
    if (norm < 810000 || norm > 1210000) return {};
    constexpr auto degrees=180.0/3.14159265358979323846;
    // Roll is undefined with the X axis vertical.
    if (y*y+z*z < 10000) return {};
    return {true, static_cast<int>(std::lround(std::atan2(y,z)*degrees)),
                  static_cast<int>(std::lround(std::atan2(-x,std::sqrt(y*y+z*z))*degrees))};
}
enum class MotionRead { pending, sample, failed, unavailable };
class MotionProvider {
public:
    virtual ~MotionProvider()=default;
    virtual bool begin() noexcept=0;
    virtual MotionRead read(MotionSample &) noexcept=0;
    virtual bool stop() noexcept=0;
    virtual bool simulated() const noexcept=0;
};
enum class SensorStatus { idle, starting, live, failed, unavailable };
class SensorManager {
public:
    explicit SensorManager(MotionProvider &provider) noexcept : provider_(provider) {}
    SensorManager(const SensorManager &)=delete;
    SensorManager &operator=(const SensorManager &)=delete;
    void open() noexcept { close(); }
    void close() noexcept { finish(SensorStatus::idle); }
    bool simulated() const noexcept { return provider_.simulated(); }
    SensorStatus status() const noexcept { return status_; }
    const std::optional<MotionSample> &sample() const noexcept { return sample_; }
    MotionTilt tilt() const noexcept { return tilt_; }
    bool toggle(std::uint64_t now) noexcept {
        if (active_) { finish(SensorStatus::idle); return true; }
        if (cleanup_pending_ && !provider_.stop()) { status_=SensorStatus::failed; return true; }
        cleanup_pending_=true;
        if (!provider_.begin()) { finish(SensorStatus::failed); return true; }
        active_=true; status_=SensorStatus::starting;
        started_=last_=now; first_=true;
        return true;
    }
    bool poll(std::uint64_t now) noexcept {
        if (!active_) return false;
        if (now<last_) { finish(SensorStatus::failed); return true; }
        if (now-started_>=30000) { finish(SensorStatus::idle); return true; }
        // Poll initialization faster than full screen updates.
        const auto period=status_==SensorStatus::starting ? 25u : 250u;
        if (!first_ && now-last_<period) return false;
        first_=false; last_=now;
        MotionSample reading{};
        switch(provider_.read(reading)) {
        case MotionRead::pending:
            if (sample_) { sample_.reset(); tilt_={}; status_=SensorStatus::starting; return true; }
            return false;
        case MotionRead::sample:
            for (unsigned i=0;i<3;++i) {
                if (reading.accel_mg[i]<-4000 || reading.accel_mg[i]>4000 ||
                    reading.gyro_mdps[i]<-500000 || reading.gyro_mdps[i]>500000) {
                    finish(SensorStatus::failed); return true;
                }
            }
            sample_=reading; tilt_=motion_tilt(reading); status_=SensorStatus::live; return true;
        case MotionRead::failed: finish(SensorStatus::failed); return true;
        case MotionRead::unavailable: finish(SensorStatus::unavailable); return true;
        }
        return false;
    }
private:
    void finish(SensorStatus desired) noexcept {
        active_=false; sample_.reset(); tilt_={};
        if (cleanup_pending_) cleanup_pending_=!provider_.stop();
        status_=cleanup_pending_ ? SensorStatus::failed : desired;
    }
    MotionProvider &provider_;
    std::optional<MotionSample> sample_;
    MotionTilt tilt_{};
    std::uint64_t started_=0,last_=0;
    SensorStatus status_=SensorStatus::idle;
    bool active_=false,cleanup_pending_=false,first_=false;
};
} // namespace basalt
