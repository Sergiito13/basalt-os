#include "basalt/ble_inspector.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
using namespace basalt;
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " #x "\n"; return 1; } } while (false)
struct Provider final : BleSurvey {
    int starts = 0, cancels = 0;
    bool accepted = true;
    Result result = Result::ready;
    BleScan scan{};
    bool start() noexcept override { ++starts; return accepted; }
    Result poll(BleScan &out) noexcept override { if(result==Result::ready) {out=scan;scan.clear();} return result; }
    void cancel() noexcept override { ++cancels; scan = {}; }
    bool simulated() const noexcept override { return true; }
};
int main() {
    BleAdvertisement report{};
    const std::uint8_t payload[] = {5,9,'D','E','M','O',3,3,0x0f,0x18,5,5,0x78,0x56,0x34,0x12};
    CHECK(parse_ble_advertisement(payload,sizeof payload,-60,report));
    CHECK(std::strcmp(report.name.data(),"DEMO")==0 && report.rssi==-60 &&
          report.uuid_count==2 && std::strcmp(report.uuids[0].data(),"180F")==0 &&
          std::strcmp(report.uuids[1].data(),"12345678")==0);
    const std::uint8_t malformed[]={5,9,'X'};
    CHECK(!parse_ble_advertisement(malformed,sizeof malformed,-10,report) && !report.name[0] && !report.uuid_count);
    const std::uint8_t full128[]={17,7,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
    CHECK(parse_ble_advertisement(full128,sizeof full128,-55,report) &&
          std::strcmp(report.uuids[0].data(),"0F0E0D0C-0B0A-0908-0706-050403020100")==0);
    const std::uint8_t invalid_name[]={4,8,'A',0,255,1,0xff};
    CHECK(parse_ble_advertisement(invalid_name,sizeof invalid_name,127,report) &&
          std::strcmp(report.name.data(),"A??")==0 && report.rssi==127);
    const std::uint8_t service_data[]={6,0x16,0xaa,0xfe,'x','y','z'};
    CHECK(parse_ble_advertisement(service_data,sizeof service_data,-70,report) &&
          report.uuid_count==1 && std::strcmp(report.uuids[0].data(),"FEAA")==0 && !report.name[0]);
    const std::uint8_t bad_service_data[]={2,0x16,0xaa};
    CHECK(!parse_ble_advertisement(bad_service_data,sizeof bad_service_data,-70,report));
    const std::uint8_t many[]={9,3,1,0,2,0,3,0,4,0};
    CHECK(parse_ble_advertisement(many,sizeof many,-50,report) && report.uuid_count==3 && report.more_uuids);
    BleScan scan{};
    for(int i=0;i<20;++i) scan.add(report);
    CHECK(scan.count==BleScan::limit && scan.truncated);
    CHECK(!parse_ble_advertisement(nullptr,1,-50,report));
    std::array<std::uint8_t,32> fuzz{};
    std::uint32_t random=0x12345678;
    for (unsigned i=0;i<2048;++i) {
        for(auto &byte : fuzz) { random=random*1664525u+1013904223u; byte=static_cast<std::uint8_t>(random>>24); }
        if(parse_ble_advertisement(fuzz.data(),i%33,-50,report)) {
            CHECK(report.name.back()==0 && report.uuid_count>=0 && report.uuid_count<=BleAdvertisement::uuid_limit);
            for(int j=0;j<report.uuid_count;++j) CHECK(report.uuids[j].back()==0);
        } else CHECK(!report.name[0] && !report.uuid_count);
    }
    Provider p; BleInspector b(p);
    b.open(); CHECK(p.starts==0 && b.status()==BleInspector::Status::idle);
    p.scan.add(report);
    CHECK(b.start(100) && p.starts==1 && b.status()==BleInspector::Status::scanning);
    CHECK(b.poll(101) && b.scan().count==1 && b.status()==BleInspector::Status::ready && b.simulated());
    CHECK(b.detail() && b.detail_open() && b.escape() && !b.detail_open());
    CHECK(b.start(200) && b.scan().count==0); p.result=BleSurvey::Result::pending;
    CHECK(!b.poll(201) && b.escape() && b.scan().count==0 && b.status()==BleInspector::Status::cancelled);
    CHECK(b.start(300) && b.poll(10300) && b.status()==BleInspector::Status::error && b.scan().count==0);
    p.accepted=false; CHECK(b.start(11000) && b.status()==BleInspector::Status::busy);
    b.close(); CHECK(b.scan().count==0 && b.status()==BleInspector::Status::idle);
    p.accepted=true; p.result=BleSurvey::Result::fault;
    CHECK(b.start(12000)&&b.poll(12001)&&b.status()==BleInspector::Status::fault&&!b.start(12002));
}
