#include "basalt/system_clock.hpp"
#include <cstdio>

namespace basalt {
namespace {
constexpr std::int64_t min_epoch = 946684800; // 2000-01-01 UTC
constexpr std::int64_t max_epoch = 4102444799LL; // 2099-12-31 UTC
constexpr bool leap(int y) noexcept { return y % 4 == 0 && (y % 100 != 0 || y % 400 == 0); }
constexpr int month_days(int y, int m) noexcept {
    constexpr int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    return days[m-1] + (m == 2 && leap(y));
}
constexpr bool valid_epoch(std::int64_t s) noexcept { return s >= min_epoch && s <= max_epoch; }
std::int64_t days_from(int y, int m, int d) noexcept {
    std::int64_t n = 0;
    for (int year = 1970; year < y; ++year) n += leap(year) ? 366 : 365;
    for (int month = 1; month < m; ++month) n += month_days(y, month);
    return n + d - 1;
}
struct Civil { int y, m, d, h, min, s; };
Civil civil(std::int64_t value) noexcept {
    auto days = value / 86400;
    auto seconds = static_cast<int>(value % 86400);
    int y = 1970, m = 1;
    while (days >= (leap(y) ? 366 : 365)) { days -= leap(y) ? 366 : 365; ++y; }
    while (days >= month_days(y,m)) { days -= month_days(y,m); ++m; }
    return {y,m,static_cast<int>(days)+1,seconds/3600,seconds/60%60,seconds%60};
}
bool digits(std::string_view v, std::size_t pos, std::size_t len, int &out) noexcept {
    out = 0;
    for (std::size_t i = pos; i < pos+len; ++i) {
        if (v[i] < '0' || v[i] > '9') return false;
        out = 10*out + v[i]-'0';
    }
    return true;
}
bool parse(std::string_view v, std::int64_t &epoch) noexcept {
    if (v.size()!=19 || v[4]!='-' || v[7]!='-' || v[10]!=' ' || v[13]!=':' || v[16]!=':') return false;
    Civil c{};
    if (!digits(v,0,4,c.y) || !digits(v,5,2,c.m) || !digits(v,8,2,c.d) ||
        !digits(v,11,2,c.h) || !digits(v,14,2,c.min) || !digits(v,17,2,c.s)) return false;
    if (c.y<2000 || c.y>2099 || c.m<1 || c.m>12 || c.d<1 || c.d>month_days(c.y,c.m) ||
        c.h>23 || c.min>59 || c.s>59) return false;
    epoch = days_from(c.y,c.m,c.d)*86400 + c.h*3600 + c.min*60 + c.s;
    return valid_epoch(epoch);
}
std::int64_t last_sunday_utc(int year, int month) noexcept {
    // Epoch day zero was Thursday; weekday zero is Sunday.
    const auto last = days_from(year,month,month_days(year,month));
    return (last - (last+4)%7)*86400 + 3600;
}
} // namespace

bool SystemClock::set_utc(std::string_view iso, std::uint64_t monotonic) noexcept {
    std::int64_t next;
    if (!parse(iso,next)) return false;
    epoch_ = next;
    anchored_ms_ = monotonic;
    last_ms_ = monotonic;
    invalidated_ = false;
    manual_ = true;
    return true;
}
bool SystemClock::set_zone(std::string_view zone) noexcept {
    if (zone=="utc") zone_=ClockZone::utc;
    else if (zone=="canarias") zone_=ClockZone::canarias;
    else if (zone=="madrid") zone_=ClockZone::madrid;
    else return false;
    return true;
}
const char *SystemClock::zone_name() const noexcept {
    switch (zone_) {
    case ClockZone::utc: return "UTC";
    case ClockZone::canarias: return "Canarias";
    case ClockZone::madrid: return "Madrid";
    }
    return "N/D";
}
ClockReading SystemClock::reading(std::uint64_t now) const noexcept {
    if (manual_) {
        if (invalidated_ || now < last_ms_) { invalidated_ = true; return {}; }
        last_ms_ = now;
        const auto elapsed = (now-anchored_ms_)/1000;
        if (elapsed > static_cast<std::uint64_t>(max_epoch-epoch_)) return {};
        return {epoch_+static_cast<std::int64_t>(elapsed),ClockSource::manual};
    }
    const auto utc = host_ ? host_() : 0;
    return valid_epoch(utc) ? ClockReading{utc,ClockSource::host} : ClockReading{};
}
bool SystemClock::format_utc(std::int64_t s, std::array<char,20> &out) noexcept {
    out.fill(0);
    if (!valid_epoch(s)) return false;
    const auto c = civil(s);
    return std::snprintf(out.data(),out.size(),"%04d-%02d-%02d %02d:%02d:%02d",c.y,c.m,c.d,c.h,c.min,c.s)==19;
}
int SystemClock::offset_minutes(std::int64_t utc, ClockZone zone) noexcept {
    if (!valid_epoch(utc) || zone==ClockZone::utc) return 0;
    const auto year=civil(utc).y;
    const bool summer=utc>=last_sunday_utc(year,3) && utc<last_sunday_utc(year,10);
    return (zone==ClockZone::madrid ? 60 : 0) + (summer ? 60 : 0);
}
const ClockDisplay *SystemClock::display(std::uint64_t now) const noexcept {
    const auto r=reading(now);
    if (!r.available()) return nullptr;
    if (cached_minute_!=r.utc/60 || cached_zone_!=zone_) {
        const auto c=civil(r.utc+offset_minutes(r.utc,zone_)*60);
        std::snprintf(display_.time.data(),display_.time.size(),"%02d:%02d",c.h,c.min);
        std::snprintf(display_.date.data(),display_.date.size(),"%04d-%02d-%02d",c.y,c.m,c.d);
        constexpr const char *days[]={"Dom","Lun","Mar","Mi\xc3\xa9","Jue","Vie","S\xc3\xa1" "b"};
        constexpr const char *months[]={"Ene","Feb","Mar","Abr","May","Jun","Jul","Ago","Sep","Oct","Nov","Dic"};
        const auto weekday=(days_from(c.y,c.m,c.d)+4)%7;
        std::snprintf(display_.label.data(),display_.label.size(),"%s, %02d %s %04d",days[weekday],c.d,months[c.m-1],c.y);
        cached_minute_=r.utc/60; cached_zone_=zone_;
    }
    return &display_;
}
} // namespace basalt
