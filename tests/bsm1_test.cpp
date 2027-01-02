#include "bsm1.hpp"
#include <cstdio>
#include <cstring>
#include <iostream>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
using namespace basalt::device::bsm1;
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " << #x << '\n'; return 1; } } while(false)

int main(int argc,char **argv) {
    Sample a{};
    a.ms=2000; a.heap=128000; a.heap_min=100000; a.wifi=a.ble=Radio::idle;
    a.tasks[0]={1,TaskName::app_main,8192}; a.count=1; a.reset=Reset::power_on;
    Sample b{};
    b.ms=4000; b.heap=120000; b.heap_min=90000; b.temperature=421; b.battery=3980;
    b.wifi=Radio::connected; b.ble=Radio::unavailable;
    b.tasks[0]={1,TaskName::app_main,7500}; b.tasks[1]={2,TaskName::generic,1024};
    b.count=2; b.complete=true; b.reset=Reset::task_wdt;
    Line line{};
    const auto len=format(a,line);
    CHECK(len>0 && len<=max_line && line[len-1]=='\n');
    if (argc==2 && std::strcmp(argv[1],"--emit")==0) {
        #ifdef _WIN32
        CHECK(_setmode(_fileno(stdout),_O_BINARY)>=0);
        #endif
        std::fwrite(line.data(),1,len,stdout);
        const auto n=format(b,line); CHECK(n>0); std::fwrite(line.data(),1,n,stdout);
        return 0;
    }
    auto bad=a; bad.heap_min=bad.heap+1; CHECK(format(bad,line)==0);
    bad=a; bad.ms=max_ms+1; CHECK(format(bad,line)==0);
    bad=a; bad.battery=0; CHECK(format(bad,line)==0);
    bad=a; bad.temperature=1251; CHECK(format(bad,line)==0);
    bad=a; bad.wifi=static_cast<Radio>(255); CHECK(format(bad,line)==0);
    bad=a; bad.reset=static_cast<Reset>(255); CHECK(format(bad,line)==0);
    bad=a; bad.count=2; bad.tasks[1]={1,TaskName::idle0,1}; CHECK(format(bad,line)==0);
    bad=a; bad.count=2; bad.tasks[1]={2,TaskName::app_main,1}; CHECK(format(bad,line)==0);
    bad=a; bad.count=0; bad.complete=true; CHECK(format(bad,line)==0);
    bad=a; bad.count=9; CHECK(format(bad,line)==0);
    bad=a; bad.tasks[0].name=static_cast<TaskName>(255); CHECK(format(bad,line)==0);
    bad=a; bad.tasks[0].id=0; CHECK(format(bad,line)==0);
    CHECK(format(b,line)>0);
    Cadence cadence;
    CHECK(!cadence.due(false,0)); CHECK(cadence.due(true,1));
    CHECK(!cadence.due(true,2000)); CHECK(cadence.due(true,2001));
    CHECK(!cadence.due(false,4001)); CHECK(!cadence.due(true,4000));
    CHECK(cadence.due(true,4001)); // no backlog; one sample after wait
    CHECK(!cadence.due(true,3999)); // rollback fails closed until time catches up
    CHECK(cadence.due(true,10001)); CHECK(!cadence.due(true,10002));
    BatteryCache cache;
    CHECK(!cache.get(0,true)); cache.observe(3980,100,true);
    CHECK(cache.get(100,true)==3980 && cache.get(4099,true)==3980);
    CHECK(!cache.get(4100,true) && !cache.get(99,true) && !cache.get(100,false));
    cache.observe(0,200,true); CHECK(!cache.get(200,true));
    cache.observe(3980,300,false); CHECK(!cache.get(300,true));
    return 0;
}
