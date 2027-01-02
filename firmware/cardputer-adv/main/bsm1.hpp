#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace basalt::device::bsm1 {
constexpr std::size_t max_line=1024, max_tasks=8;
constexpr std::uint64_t max_ms=9007199254740991ULL, cadence_ms=2000, battery_expiry_ms=4000;
enum class Radio : std::uint8_t { idle,busy,scanning,connected,fault,unavailable };
enum class Reset : std::uint8_t { power_on,software,task_wdt,int_wdt,watchdog,panic,brownout,other };
enum class TaskName : std::uint8_t { app_main,idle0,idle1,wifi_survey,wifi_link,ble_survey,generic };
struct TaskSample { std::uint32_t id{}; TaskName name=TaskName::generic; std::uint32_t stack{}; };
struct Sample {
    std::uint64_t ms{};
    std::uint32_t heap{}, heap_min{};
    std::optional<int> temperature{};
    std::optional<std::uint32_t> battery{};
    Radio wifi=Radio::unavailable, ble=Radio::unavailable;
    std::array<TaskSample,max_tasks> tasks{};
    std::size_t count{};
    bool complete=false;
    Reset reset=Reset::other;
};
using Line=std::array<char,max_line>;

// Fixed output, no caller strings, floating-point formatting or allocations.
class Writer {
    Line &out_; std::size_t used_=0; bool good_=true;
  public:
    explicit Writer(Line &out) noexcept:out_(out) {}
    void push(char c) noexcept { if (used_==out_.size()) good_=false; else out_[used_++]=c; }
    void text(std::string_view s) noexcept { for (char c:s) push(c); }
    void number(std::uint64_t n) noexcept {
        char digits[20]; std::size_t count=0;
        do { digits[count++]=char('0'+n%10); n/=10; } while(n);
        while(count) push(digits[--count]);
    }
    void decimal(std::optional<int> n) noexcept {
        if (!n) { text("null"); return; }
        if (*n<0) { push('-'); number(static_cast<std::uint64_t>(-static_cast<std::int64_t>(*n))); }
        else number(static_cast<std::uint64_t>(*n));
    }
    std::size_t size() const noexcept { return good_ ? used_ : 0; }
};
inline constexpr std::array<std::string_view,6> radios{"idle","busy","scanning","connected","fault","unavailable"};
inline constexpr std::array<std::string_view,8> resets{"power_on","software","task_wdt","int_wdt","watchdog","panic","brownout","other"};
inline constexpr std::array<std::string_view,6> named_tasks{"app_main","idle0","idle1","wifi_survey","wifi_link","ble_survey"};
inline bool valid(const Sample &s) noexcept {
    if (s.ms>max_ms || s.heap_min>s.heap || s.count>max_tasks || (s.complete&&!s.count) ||
        (s.temperature&&(*s.temperature< -400||*s.temperature>1250)) ||
        (s.battery&&(*s.battery==0||*s.battery>10000)) ||
        static_cast<unsigned>(s.wifi)>=radios.size() || static_cast<unsigned>(s.ble)>=radios.size() ||
        static_cast<unsigned>(s.reset)>=resets.size()) return false;
    for (std::size_t i=0;i<s.count;++i) {
        const auto &task=s.tasks[i];
        if (!task.id || static_cast<unsigned>(task.name)>static_cast<unsigned>(TaskName::generic)) return false;
        for (std::size_t j=0;j<i;++j)
            if (task.id==s.tasks[j].id || (task.name!=TaskName::generic && task.name==s.tasks[j].name)) return false;
    }
    return true;
}
inline std::size_t format(const Sample &s,Line &line) noexcept {
    if (!valid(s)) return 0;
    Writer w(line);
    w.text("BSM1 {\"ms\":"); w.number(s.ms);
    w.text(",\"heap\":"); w.number(s.heap);
    w.text(",\"heapMin\":"); w.number(s.heap_min);
    w.text(",\"tempDeciC\":"); w.decimal(s.temperature);
    w.text(",\"batteryMv\":"); if(s.battery) w.number(*s.battery); else w.text("null");
    w.text(",\"wifi\":\""); w.text(radios[static_cast<unsigned>(s.wifi)]);
    w.text("\",\"ble\":\""); w.text(radios[static_cast<unsigned>(s.ble)]);
    w.text("\",\"tasks\":[");
    for (std::size_t i=0;i<s.count;++i) {
        const auto &task=s.tasks[i]; if(i) w.push(',');
        w.push('['); w.number(task.id); w.text(",\"");
        if(task.name==TaskName::generic) {w.text("task-"); w.number(task.id);}
        else w.text(named_tasks[static_cast<unsigned>(task.name)]);
        w.text("\","); w.number(task.stack); w.push(']');
    }
    w.text("],\"tasksComplete\":"); w.text(s.complete?"true":"false");
    w.text(",\"reset\":\""); w.text(resets[static_cast<unsigned>(s.reset)]); w.text("\"}\n");
    return w.size();
}
class Cadence {
    std::optional<std::uint64_t> last_{};
  public:
    bool due(bool eligible,std::uint64_t now) noexcept {
        if (!eligible || (last_ && (now<*last_ || now-*last_<cadence_ms))) return false;
        last_=now; return true;
    }
};
class BatteryCache {
    std::uint64_t seen_{}; std::optional<std::uint32_t> value_{};
  public:
    void clear() noexcept { value_.reset(); }
    void observe(int mv,std::uint64_t now,bool radios_idle) noexcept {
        if (!radios_idle||mv<=0||mv>10000) {clear();return;}
        seen_=now; value_=static_cast<std::uint32_t>(mv);
    }
    std::optional<std::uint32_t> get(std::uint64_t now,bool radios_idle) const noexcept {
        return radios_idle&&now>=seen_&&now-seen_<battery_expiry_ms ? value_ : std::nullopt;
    }
};
} // namespace basalt::device::bsm1
