#include "windows_network.hpp"

#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>
#include <icmpapi.h>

#include <chrono>
#include <cstring>
#include <vector>

namespace basalt::preview {
namespace {

IPv4 from_native(DWORD raw) noexcept {
    IPv4 value{};
    std::memcpy(value.data(), &raw, value.size());
    return value;
}

PingReply echo(IPv4 address, std::uint16_t timeout_ms) noexcept {
    IPAddr target{};
    std::memcpy(&target, address.data(), address.size());
    const auto handle = IcmpCreateFile();
    if (handle == INVALID_HANDLE_VALUE) return {PingStatus::error};
    char payload[] = "Basalt";
    alignas(ICMP_ECHO_REPLY) char buffer[sizeof(ICMP_ECHO_REPLY) + sizeof(payload) + 8]{};
    const auto count = IcmpSendEcho(handle, target, payload, sizeof(payload), nullptr, buffer, sizeof(buffer), timeout_ms);
    const auto error = count ? NO_ERROR : GetLastError();
    IcmpCloseHandle(handle);
    if (!count) return {error == IP_REQ_TIMED_OUT ? PingStatus::timeout : PingStatus::error};
    ICMP_ECHO_REPLY reply{};
    std::memcpy(&reply, buffer, sizeof(reply));
    if (reply.Status == IP_SUCCESS) return {PingStatus::reply, static_cast<std::uint32_t>(reply.RoundTripTime)};
    return {reply.Status == IP_REQ_TIMED_OUT ? PingStatus::timeout : PingStatus::error};
}

} // namespace

NetSnapshot WindowsNetwork::snapshot() noexcept {
    NetSnapshot result;
    result.states.fill(NetState::error);
    try {
        constexpr ULONG capacity = 32 * 1024;
        std::vector<std::uint64_t> storage(capacity / sizeof(std::uint64_t));
        ULONG bytes = capacity;
        auto *adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(storage.data());
        const auto status = GetAdaptersAddresses(AF_INET,
            GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST,
            nullptr, adapters, &bytes);
        if (status == ERROR_NO_DATA) {
            result.states.fill(NetState::absent);
            return result;
        }
        if (status != NO_ERROR) return result;
        result.states.fill(NetState::absent);
        for (auto *a = adapters; a; a = a->Next) {
            if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
            if (a->IfType == IF_TYPE_IEEE80211) result.states[0] = NetState::present;
            const auto v4 = [](const SOCKET_ADDRESS& address) {
                if (!address.lpSockaddr || address.iSockaddrLength < static_cast<int>(sizeof(sockaddr_in)) ||
                    address.lpSockaddr->sa_family != AF_INET) return false;
                return reinterpret_cast<const sockaddr_in *>(address.lpSockaddr)->sin_addr.s_addr != 0;
            };
            for (auto *u = a->FirstUnicastAddress; u; u = u->Next)
                if (v4(u->Address)) result.states[1] = NetState::present;
            for (auto *g = a->FirstGatewayAddress; g; g = g->Next)
                if (v4(g->Address)) result.states[2] = NetState::present;
            for (auto *d = a->FirstDnsServerAddress; d; d = d->Next)
                if (v4(d->Address)) result.states[3] = NetState::present;
        }
    } catch (...) {
        result.states.fill(NetState::error);
    }
    return result;
}

bool WindowsNetwork::ipv4(NetworkInfo &info) noexcept {
    try {
        DWORD selected = 0;
        // Route lookup only. This does not transmit a packet.
        DWORD example{};
        const IPv4 public_route{1, 1, 1, 1};
        std::memcpy(&example, public_route.data(), public_route.size());
        const bool has_route = GetBestInterface(example, &selected) == NO_ERROR;
        ULONG bytes = 0;
        if (GetIpAddrTable(nullptr, &bytes, FALSE) != ERROR_INSUFFICIENT_BUFFER || bytes < sizeof(MIB_IPADDRTABLE))
            return false;
        std::vector<DWORD> storage((bytes + sizeof(DWORD) - 1) / sizeof(DWORD));
        auto *table = reinterpret_cast<MIB_IPADDRTABLE *>(storage.data());
        if (GetIpAddrTable(table, &bytes, FALSE) != NO_ERROR) return false;
        bool found = false;
        for (DWORD i = 0; i < table->dwNumEntries; ++i) {
            const auto &row = table->table[i];
            const auto ip = from_native(row.dwAddr);
            if (ip[0] == 0 || ip[0] == 127 || (row.wType & (MIB_IPADDR_DISCONNECTED | MIB_IPADDR_DELETED)))
                continue;
            if (!found || (has_route && row.dwIndex == selected)) {
                info = {ip, from_native(row.dwMask)};
                found = true;
            }
            if (has_route && row.dwIndex == selected) return true;
        }
        return found;
    } catch (...) {
        return false;
    }
}

bool WindowsNetwork::interfaces(Visit visit, void *context) noexcept {
    try {
        ULONG size = 0;
        if (GetIfTable(nullptr, &size, TRUE) != ERROR_INSUFFICIENT_BUFFER || size < sizeof(MIB_IFTABLE))
            return false;
        std::vector<DWORD> adapters((size + sizeof(DWORD) - 1) / sizeof(DWORD));
        auto *table = reinterpret_cast<MIB_IFTABLE *>(adapters.data());
        if (GetIfTable(table, &size, TRUE) != NO_ERROR) return false;
        ULONG addr_size = 0;
        if (GetIpAddrTable(nullptr, &addr_size, FALSE) != ERROR_INSUFFICIENT_BUFFER ||
            addr_size < sizeof(MIB_IPADDRTABLE)) return false;
        std::vector<DWORD> addresses((addr_size + sizeof(DWORD) - 1) / sizeof(DWORD));
        auto *ip_table = reinterpret_cast<MIB_IPADDRTABLE *>(addresses.data());
        if (GetIpAddrTable(ip_table, &addr_size, FALSE) != NO_ERROR) return false;
        for (DWORD i = 0; i < table->dwNumEntries; ++i) {
            const auto &row = table->table[i];
            const bool active = row.dwOperStatus == IF_OPER_STATUS_OPERATIONAL ||
                                row.dwOperStatus == IF_OPER_STATUS_CONNECTED;
            NetworkInterface entry{row.dwIndex, active, false, {}};
            for (DWORD j = 0; j < ip_table->dwNumEntries; ++j) {
                const auto &ip_row = ip_table->table[j];
                if (ip_row.dwIndex != row.dwIndex || !ip_row.dwAddr ||
                    (ip_row.wType & MIB_IPADDR_DELETED)) continue;
                entry.has_ipv4 = true;
                entry.info = {from_native(ip_row.dwAddr), from_native(ip_row.dwMask)};
                break;
            }
            if (!visit(context, entry)) break;
        }
        return true;
    } catch (...) {
        return false;
    }
}

PingStart WindowsNetwork::start_ping(IPv4 address, std::uint16_t timeout_ms) noexcept {
    try {
        if (probe_.valid()) {
            if (probe_.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) return PingStart::busy;
            (void)probe_.get();
        }
        probe_ = std::async(std::launch::async, echo, address, timeout_ms);
        return PingStart::started;
    } catch (...) {
        return PingStart::error;
    }
}

PingReply WindowsNetwork::poll_ping() noexcept {
    try {
        if (probe_.valid()) {
            if (probe_.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) return {PingStatus::pending};
            return probe_.get();
        }
    } catch (...) {
    }
    return {PingStatus::error};
}

} // namespace basalt::preview
