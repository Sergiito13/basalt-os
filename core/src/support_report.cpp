#include "basalt/resource_monitor.hpp"

#include <cstdio>
#include <cstring>

namespace basalt {
namespace {
using Line = ResourceMonitor::ReportLine;
constexpr const char *nd = "N/D";

void pair(Line &line, const char *label, const char *value) noexcept {
    std::snprintf(line.data(), line.size(), "%s: %s", label, value);
}

// Build versions only; reject free-form provider text, paths, IPs, line breaks
// and extended identifiers. A noncanonical version is unavailable, not echoed.
bool version_valid(std::string_view version) noexcept {
    if (!version.empty() && version.front() == 'v') version.remove_prefix(1);
    unsigned groups = 1, digits = 0;
    for (const char ch : version) {
        if (ch >= '0' && ch <= '9' && digits < 4) { ++digits; continue; }
        if (ch != '.' || !digits || groups == 3) return false;
        ++groups;
        digits = 0;
    }
    return groups == 3 && digits > 0;
}

const char *check_text(CheckState state) noexcept {
    switch (state) {
    case CheckState::ok: return "OK observado";
    case CheckState::warning: return "Aviso";
    case CheckState::failed: return "Fallo";
    case CheckState::deferred: return "Pendiente";
    case CheckState::simulated: return "Simulado";
    case CheckState::unknown: return nd;
    }
    return nd;
}
const char *capability_status(CapabilityState state) noexcept {
    return state == CapabilityState::unknown || state == CapabilityState::unavailable
        ? nd : capability_text(state);
}
const char *reset_name(EventCode code) noexcept {
    switch (code) {
    case EventCode::reset_software: return "Software";
    case EventCode::reset_watchdog: return "Watchdog";
    case EventCode::reset_panic: return "Excepcion";
    case EventCode::reset_brownout: return "Voltaje";
    default: return nullptr;
    }
}
struct EventSummary {
    const char *boot = nd, *reset = nd;
    unsigned info = 0, warnings = 0, errors = 0;
};
EventSummary summarize(const EventLog *log) noexcept {
    EventSummary result;
    if (!log) return result;
    for (std::size_t index = 0; index < log->size(); ++index) {
        const auto event = log->newest(index);
        if (!event) break;
        if (result.boot == nd && (event->code == EventCode::boot || event->code == EventCode::simulated_boot))
            result.boot = event->code == EventCode::simulated_boot ? "Simulado" : "Observado";
        if (result.reset == nd)
            if (const auto *name = reset_name(event->code)) result.reset = name;
        switch (describe(event->code).level) {
        case EventLevel::info: ++result.info; break;
        case EventLevel::warning: ++result.warnings; break;
        case EventLevel::error: ++result.errors; break;
        }
    }
    return result;
}
void count(Line &line, const char *label, std::uint32_t number, bool known) noexcept {
    if (!known) return pair(line, label, nd);
    std::snprintf(line.data(), line.size(), "%s: %lu", label, static_cast<unsigned long>(number));
}
} // namespace

bool ResourceMonitor::open_report(bool simulated) noexcept {
    if (!active_ || page_ != 0 || report_open() || capabilities_open_ || hardware_step_ != HardwareStep::off)
        return false;
    report_simulated_ = simulated || source_ == Source::windows;
    report_page_ = 0;
    return true;
}
bool ResourceMonitor::close_report() noexcept {
    if (!report_open()) return false;
    report_page_ = -1;
    return true;
}
bool ResourceMonitor::select_report(bool next) noexcept {
    if (!report_open()) return false;
    const int page = report_page_ + (next ? 1 : -1);
    if (page < 0 || page >= report_pages) return false;
    report_page_ = static_cast<std::int8_t>(page);
    return true;
}

void ResourceMonitor::report_line(int index, const HardwareCapabilities *hardware, ReportLine &line) const noexcept {
    line = {};
    if (!report_open() || index < 0 || index >= report_rows) return;
    const bool adv = !report_simulated_ && source_ == Source::cardputer;
    const auto numeric = [adv](const Value &value, bool valid = true) {
        return adv && valid && std::strcmp(value.data(), "No disponible") != 0 ? value.data() : nd;
    };
    if (index >= 16 && index < 23) {
        const auto row = index - 16;
        const auto status = hardware ? hardware->state(static_cast<HardwareCapability>(row)) : CapabilityState::unknown;
        return pair(line, capability_label(row), capability_status(status));
    }
    if (index >= 23) {
        const auto events = summarize(events_);
        switch (index) {
        case 23: return count(line, "Eventos RAM", events_ ? static_cast<std::uint32_t>(events_->size()) : 0, events_);
        case 24: return count(line, "Info", events.info, events_);
        case 25: return count(line, "Avisos", events.warnings, events_);
        case 26: return count(line, "Errores", events.errors, events_);
        case 27: return count(line, "Perdidos", events_ ? events_->overwritten() : 0, events_);
        default: return;
        }
    }
    switch (index) {
    case 0: return pair(line, "BasaltOS soporte", "v1 RAM");
    case 1: return pair(line, "Version", version_valid(lines_[0][5].data()) ? lines_[0][5].data() : nd);
    case 2: return pair(line, "Modo", report_simulated_ ? "SIM" : adv ? "ADV" : nd);
    case 3: return pair(line, "Inicio", summarize(events_).boot);
    case 4: return pair(line, "Reset", summarize(events_).reset);
    case 5: return pair(line, "Muestra", sampled_ ? "Existente" : nd);
    case 6: return pair(line, "RAM/pila", adv ? check_text(diagnostic_state(0)) : nd);
    case 7: return pair(line, "Heap total", numeric(lines_[0][0], report_evidence_ & 1));
    case 8: return pair(line, "Heap libre", numeric(lines_[0][1], report_evidence_ & 2));
    case 9: return pair(line, "Heap min", numeric(lines_[0][2], report_evidence_ & 4));
    case 10: return pair(line, "Bloque max", numeric(margins_[0]));
    case 11: return pair(line, "Pila min", numeric(lines_[0][3]));
    case 12:
        if (!adv || !diagnostics_ || !diagnostics_->flash_known) return pair(line, "Flash margen", nd);
        std::snprintf(line.data(), line.size(), "Flash margen: %lu KiB", static_cast<unsigned long>(diagnostics_->flash_kib));
        return;
    case 13: return pair(line, "Flash estado", adv ? check_text(diagnostic_state(1)) : nd);
    case 14: return pair(line, "Ajustes inicio", check_text(diagnostic_state(2)));
    case 15: return pair(line, "NVS", check_text(diagnostic_state(6)));
    default: return;
    }
}

bool ResourceMonitor::copy_report(char *out, std::size_t capacity, const HardwareCapabilities *hardware) const noexcept {
    if (!out || !capacity) return false;
    *out = 0;
    if (!report_open() || capacity < report_capacity) return false;
    std::size_t used = 0;
    for (int index = 0; index < report_rows; ++index) {
        ReportLine line{};
        report_line(index, hardware, line);
        const auto length = std::strlen(line.data());
        std::memcpy(out + used, line.data(), length);
        used += length;
        out[used++] = '\n';
    }
    out[used] = 0;
    return true;
}
} // namespace basalt
