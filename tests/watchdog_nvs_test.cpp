#include "settings_nvs.hpp"
#include "history_nvs.hpp"
#include <iostream>
using namespace basalt::device;
std::uint64_t clock_ms=0, open_ms=0, read_ms=0, write_ms=0, commit_ms=0;
unsigned opened=0, closed=0, reads=0, set=0, erased=0, committed=0;
int nvs_open(const char *,int,nvs_handle_t *h) { *h=1; ++opened; clock_ms+=open_ms; return ESP_OK; }
int nvs_get_blob(nvs_handle_t,const char *,void *,std::size_t *) { ++reads; clock_ms+=read_ms; return ESP_OK; }
int nvs_set_blob(nvs_handle_t,const char *,const void *,std::size_t) { ++set; clock_ms+=write_ms; return ESP_OK; }
int nvs_erase_key(nvs_handle_t,const char *) { ++erased; clock_ms+=write_ms; return ESP_OK; }
int nvs_commit(nvs_handle_t) { ++committed; clock_ms+=commit_ms; return ESP_OK; }
void nvs_close(nvs_handle_t) { ++closed; }
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " << #x << '\n'; return 1; } } while (false)

int main() {
    WatchdogMarker rtc{};
    TaskWatchdogBackend backend;
    NvsSettingsStore settings;
    NvsHistoryStore history;
    basalt::SettingsStore::Record settings_record{};
    basalt::HistoryStore::Record history_record{};
    {
        RuntimeWatchdog w(backend,rtc,{}); CHECK(w.start()); runtime_watchdog=&w;
        CHECK(settings.read(settings_record)==basalt::SettingsStore::Read::ready);
        CHECK(settings.write(settings_record) && history.write(history_record) && history.erase());
        CHECK(opened==4 && reads==1 && set==2 && erased==1 && committed==3 && closed==4);
        open_ms=nvs_budget_ms;
        CHECK(!settings.write(settings_record)); // open returned late, close but do not mutate
        CHECK(opened==5 && closed==5 && set==2 && committed==3 && nvs_quarantined());
        CHECK(history.read(history_record)==basalt::HistoryStore::Read::io && !history.erase());
        CHECK(opened==5); // quarantined no further NVS SDK calls
        CHECK(w.finish()); runtime_watchdog=nullptr;
    }
    open_ms=0;
    {
        RuntimeWatchdog w(backend,rtc,{}); CHECK(w.start()); runtime_watchdog=&w;
        write_ms=nvs_budget_ms;
        CHECK(!settings.write(settings_record)); // already entered set, complete commit and close
        CHECK(opened==6 && closed==6 && set==3 && committed==4 && nvs_quarantined());
        CHECK(!history.write(history_record) && opened==6);
        CHECK(w.finish()); runtime_watchdog=nullptr;
    }
    write_ms=0;
    {
        RuntimeWatchdog w(backend,rtc,{}); CHECK(w.start()); runtime_watchdog=&w;
        read_ms=nvs_budget_ms;
        CHECK(history.read(history_record)==basalt::HistoryStore::Read::io);
        CHECK(opened==7 && closed==7 && reads==2 && nvs_quarantined());
        CHECK(w.finish()); runtime_watchdog=nullptr;
    }
    rtc.set(WatchdogPhase::nvs_init,false);
    {
        RuntimeWatchdog w(backend,rtc,rtc.recover(true)); CHECK(w.start()); runtime_watchdog=&w;
        CHECK(nvs_quarantined() && !sd_quarantined());
        CHECK(settings.read(settings_record)==basalt::SettingsStore::Read::io && opened==7);
        CHECK(w.finish()); runtime_watchdog=nullptr;
    }
    return 0;
}
