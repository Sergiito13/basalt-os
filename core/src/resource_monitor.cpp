#include "basalt/resource_monitor.hpp"

#include <cstdio>

namespace basalt {
namespace {
using Value = ResourceMonitor::Value;
using State = ResourceSample::State;
using Number = std::optional<std::uint64_t>;

void put(Value &line, std::string_view text) noexcept {
    const auto n = text.copy(line.data(), ResourceMonitor::value_columns);
    if (text.size() > n) line[n - 1] = '~';
    line[n] = 0;
}

} // namespace

void ResourceMonitor::format_bytes(Value &line, Number count) noexcept {
    if (!count) return put(line, "No disponible");
    constexpr const char *unit[]{"B", "KiB", "MiB", "GiB", "TiB", "PiB", "EiB"};
    std::uint64_t divisor = 1;
    unsigned i = 0;
    while (i < 6 && *count / divisor >= 1024) { divisor *= 1024; ++i; }
    const auto whole = static_cast<unsigned long long>(*count / divisor);
    if (!i) {
        std::snprintf(line.data(), line.size(), "%llu B", whole);
    } else {
        const auto tenth = static_cast<unsigned>(((*count % divisor) * 10) / divisor);
        std::snprintf(line.data(), line.size(), "%llu.%u %s", whole, tenth, unit[i]);
    }
}

namespace {
void uptime(Value &line, Number ms) noexcept {
    if (!ms) return put(line, "No disponible");
    const auto total = *ms / 1000;
    const auto days = static_cast<unsigned long long>(total / 86400);
    const auto h = static_cast<unsigned>(total / 3600 % 24);
    const auto m = static_cast<unsigned>(total / 60 % 60);
    const auto s = static_cast<unsigned>(total % 60);
    if (days) std::snprintf(line.data(), line.size(), "%llu d %02u:%02u:%02u", days, h, m, s);
    else std::snprintf(line.data(), line.size(), "%02u:%02u:%02u", h, m, s);
}

void state(Value &line, State item, const char* on, const char* off) noexcept {
    put(line, item == State::unknown ? "No disponible" : item == State::yes ? on : off);
}
// Reject missing or internally inconsistent readings. Zero is a valid critical margin.
Number valid_heap(Number value, Number total) noexcept {
    if (!value || !total || !*total || *value > *total) return {};
    return value;
}
void margin(Value &line, Number value, std::uint64_t warn, std::uint64_t critical) noexcept {
    if (!value) return put(line, "No disponible");
    put(line, *value <= critical ? "Critico" : *value <= warn ? "Bajo" : "Sin aviso");
}
} // namespace

void ResourceMonitor::open(Source source, const EventLog *log) noexcept {
    cancel_hardware();
    close_report();
    report_evidence_ = 0;
    events_ = log;
    event_revision_ = log ? log->revision() : 0;
    source_ = source;
    page_ = 0;
    sampled_ = false;
    capabilities_open_ = false;
    active_ = true;
    diagnostics_.reset();
    for (auto &page : lines_) for (auto &line : page) {
        line = {};
        put(line, "No disponible");
    }
    for (auto &line : margins_) {
        line = {};
        put(line, "No disponible");
    }
}

bool ResourceMonitor::select(bool next) noexcept {
    if (!active_ || capabilities_open_ || report_open()) return false;
    const auto page = page_ + (next ? 1 : -1);
    if (page < 0 || page >= page_count()) return false;
    page_ = page;
    return true;
}

ResourceMonitor::Mask ResourceMonitor::update(std::uint32_t now, const ResourceSample &s) noexcept {
    if (!due(now)) return 0;
    last_ = now;
    sampled_ = true;
    Mask dirty = 0;
    const bool hardware_summary = hardware_step_ == HardwareStep::overview || hardware_step_ == HardwareStep::results;
    const auto set = [&](int page, int row, auto format) {
        Value text{};
        format(text);
        auto &target = page == 2 ? margins_[row] : lines_[page][row];
        if (target != text) {
            target = text;
            if (page == page_) dirty |= static_cast<Mask>(1u << row);
            if (hardware_summary && page == 1 && row == 1) dirty |= 127;
        }
    };
    set(0, 0, [&](auto &line) { format_bytes(line, s.memory_total); });
    set(0, 1, [&](auto &line) { format_bytes(line, s.memory_free); });
    set(0, 2, [&](auto &line) { format_bytes(line, s.heap_min_free); });
    set(0, 3, [&](auto &line) { format_bytes(line, s.stack_min_free); });
    set(0, 4, [&](auto &line) { uptime(line, s.uptime_ms); });
    set(0, 5, [&](auto &line) { put(line, s.firmware.empty() ? std::string_view{"No disponible"} : s.firmware); });
    set(0, 6, [&](auto &line) { state(line, s.sd_mounted, "Montada", "No montada"); });

    set(1, 0, [&](auto &line) { format_bytes(line, s.sd_mounted == State::yes ? s.sd_free : Number{}); });
    set(1, 1, [&](auto &line) {
        if (s.battery_mv && *s.battery_mv > 0) std::snprintf(line.data(), line.size(), "%d mV", *s.battery_mv);
        else put(line, "No disponible");
    });
    set(1, 2, [&](auto &line) { state(line, s.charging, "Cargando", "No cargando"); });
    set(1, 3, [&](auto &line) {
        if (s.battery_percent && *s.battery_percent >= 0 && *s.battery_percent <= 100)
            std::snprintf(line.data(), line.size(), "%d%%", *s.battery_percent);
        else put(line, "No disponible");
    });
    set(1, 4, [&](auto &line) {
        if (!s.temperature_tenths) return put(line, "No disponible");
        const auto signed_value = static_cast<long long>(*s.temperature_tenths);
        const auto abs_value = static_cast<unsigned long long>(signed_value < 0 ? -signed_value : signed_value);
        std::snprintf(line.data(), line.size(), "%s%llu.%u C", signed_value < 0 ? "-" : "",
                      abs_value / 10, static_cast<unsigned>(abs_value % 10));
    });
    set(1, 5, [&](auto &line) { state(line, s.display, "Activa", "Inactiva"); });
    set(1, 6, [&](auto &line) { state(line, s.keyboard, "Activo", "Inactivo"); });
    // Host RAM is not the ADV allocator. Do not apply device thresholds to it.
    const auto free = source_ == Source::cardputer ? valid_heap(s.memory_free, s.memory_total) : Number{};
    const auto largest = free && s.largest_free_block && *s.largest_free_block <= *free
        ? s.largest_free_block : Number{};
    const auto minimum = source_ == Source::cardputer ? valid_heap(s.heap_min_free, s.memory_total) : Number{};
    // Preserve the existing monitor presentation; record coherence for support export only.
    report_evidence_ = static_cast<std::uint8_t>((s.memory_total && *s.memory_total ? 1 : 0) |
        (free ? 2 : 0) | (minimum && free && *minimum <= *free ? 4 : 0));
    const auto stack = source_ == Source::cardputer ? s.stack_min_free : Number{};
    set(2, 0, [&](auto &line) { format_bytes(line, largest); });
    // A warning on available contiguous memory is not a prediction of every allocation.
    set(2, 1, [&](auto &line) { margin(line, largest, heap_warn, heap_critical); });
    set(2, 2, [&](auto &line) { margin(line, minimum, heap_warn, heap_critical); });
    set(2, 3, [&](auto &line) { margin(line, stack, stack_warn, stack_critical); });
    if (diagnostics_ != s.diagnostics) {
        diagnostics_ = s.diagnostics;
        if (page_ == 3 || hardware_summary) dirty |= 127;
    }
    if (events_ && event_revision_ != events_->revision()) {
        event_revision_ = events_->revision();
        if (page_ == pages) dirty |= 127;
    }
    return dirty;
}

bool ResourceMonitor::start_hardware() noexcept {
    if (!active_ || report_open() || page_ != 3 || capabilities_open_ || hardware_step_ != HardwareStep::off) return false;
    hardware_step_ = HardwareStep::overview;
    return true;
}

bool ResourceMonitor::cancel_hardware() noexcept {
    if (hardware_step_ == HardwareStep::off) return false;
    hardware_step_ = HardwareStep::off;
    pixel_result_ = key_result_ = ManualResult::pending;
    hardware_keys_ = 0;
    return true;
}

bool ResourceMonitor::confirm_hardware(ManualResult result) noexcept {
    if (hardware_step_ == HardwareStep::overview) {
        if (result != ManualResult::passed) return false;
        hardware_step_ = HardwareStep::red;
        return true;
    }
    if (hardware_step_ >= HardwareStep::red && hardware_step_ <= HardwareStep::black) {
        if (result == ManualResult::pending) return false;
        // A failed color cannot be turned into a pass by later colors.
        if (result == ManualResult::failed || pixel_result_ == ManualResult::pending ||
            (result == ManualResult::unavailable && pixel_result_ == ManualResult::passed))
            pixel_result_ = result;
        hardware_step_ = static_cast<HardwareStep>(static_cast<unsigned>(hardware_step_) + 1);
        return true;
    }
    if (hardware_step_ != HardwareStep::keys || result == ManualResult::pending ||
        (result == ManualResult::passed && hardware_keys_ != 15)) return false;
    key_result_ = result;
    hardware_step_ = HardwareStep::results;
    return true;
}

bool ResourceMonitor::hardware_key(std::uint8_t bit) noexcept {
    if (hardware_step_ != HardwareStep::keys || (bit != 1 && bit != 2 && bit != 4 && bit != 8) ||
        (hardware_keys_ & bit)) return false;
    hardware_keys_ |= bit;
    return true;
}

const char* ResourceMonitor::hardware_result(ManualResult result) const noexcept {
    switch (result) {
    case ManualResult::pending: return "Pendiente";
    case ManualResult::passed: return hardware_simulated() ? "Sim: OK" : source_ == Source::cardputer ? "OK observado" : "Sin medicion fisica";
    case ManualResult::failed: return hardware_simulated() ? "Sim: fallo" : source_ == Source::cardputer ? "Fallo observado" : "Sin medicion fisica";
    case ManualResult::unavailable: return "No disponible";
    }
    return "No disponible";
}

const char* ResourceMonitor::hardware_value(int row) const noexcept {
    if (hardware_simulated()) return "Simulado";
    if (source_ != Source::cardputer) return "No disponible";
    if (row == 3) return lines_[1][1].data(); // existing driver reading, not health
    if (!sampled_) return "Pendiente";
    if (!diagnostics_) return "No disponible";
    const auto &d = *diagnostics_;
    if (row == 2) {
        switch (d.storage) {
        case MediaDiagnostic::ready: return "Metadatos OK";
        case MediaDiagnostic::metadata_fault: return "Fallo de lectura";
        case MediaDiagnostic::mount_unavailable: return "No montada";
        case MediaDiagnostic::ejected: return "Expulsada";
        case MediaDiagnostic::simulated: return "Simulado";
        default: return "Pendiente";
        }
    }
    const auto status = row == 0 ? d.display : d.keyboard;
    switch (status) {
    case CheckState::ok: return "OK observado";
    case CheckState::failed: return "Fallo observado";
    case CheckState::simulated: return "Simulado";
    case CheckState::deferred: return "Pendiente";
    case CheckState::warning: return "Aviso";
    default: return "No disponible";
    }
}

const char* ResourceMonitor::title() const noexcept {
    switch (source_) {
    case Source::windows: return "Monitor del sistema  SIM";
    case Source::cardputer: return "Monitor del sistema  ADV";
    default: return "Monitor del sistema";
    }
}

CheckState ResourceMonitor::diagnostic_state(int row) const noexcept {
    if (!diagnostics_) return CheckState::unknown;
    const auto &d = *diagnostics_;
    switch (row) {
    case 0: return d.memory;
    case 1: return d.flash;
    case 2: return configuration_status(d.configuration);
    case 3: return d.display;
    case 4: return d.keyboard;
    case 5: return media_status(d.storage);
    case 6: return d.nvs;
    default: return CheckState::unknown;
    }
}

const char* ResourceMonitor::value(int row) const noexcept {
    if (page_ == pages || row < 0 || row >= row_count()) return "";
    if (page_ != 3) return page_ == 2 ? margins_[row].data() : lines_[page_][row].data();
    if (!diagnostics_) return "No disponible";
    const auto &d = *diagnostics_;
    if (row == 2) {
        switch (d.configuration) {
        case ConfigurationIntegrity::crc_valid: return "CRC32 valido";
        case ConfigurationIntegrity::recovered: return "Copia recuperada";
        case ConfigurationIntegrity::defaults: return "Por defecto";
        case ConfigurationIntegrity::legacy: return "Antiguo sin CRC";
        case ConfigurationIntegrity::invalid: return "Formato/CRC invalido";
        case ConfigurationIntegrity::unreadable: return "Lectura fallida";
        default: break;
        }
    }
    if (row == 5) {
        switch (d.storage) {
        case MediaDiagnostic::deferred: return "Tras desbloqueo";
        case MediaDiagnostic::mount_unavailable: return "Montaje no listo";
        case MediaDiagnostic::metadata_pending: return "Metadatos pendientes";
        case MediaDiagnostic::ready: return "Metadatos OK";
        case MediaDiagnostic::metadata_fault: return "Lectura fallida";
        case MediaDiagnostic::simulated: return "Simulada";
        case MediaDiagnostic::ejected: return "Expulsada manualmente";
        }
    }
    switch (diagnostic_state(row)) {
    case CheckState::ok: return "OK";
    case CheckState::warning: return "Bajo";
    case CheckState::failed: return "Fallo/Critico";
    case CheckState::deferred: return "Pendiente";
    case CheckState::simulated: return "Simulado";
    case CheckState::unknown: return "No disponible";
    }
    return "No disponible";
}

const char* ResourceMonitor::label(int row) const noexcept {
    static constexpr const char* base[] = {"Memoria total", "Memoria libre", "Heap min libre",
        "Pila min libre", "Actividad", "Version", "microSD"};
    static constexpr const char* second[] = {"SD libre", "Bateria", "Carga", "Bateria %",
        "Temp. interna", "Pantalla", "Teclado"};
    static constexpr const char* health[] = {"Bloque max.", "Margen bloque", "Heap min margen", "Pila min margen"};
    static constexpr const char* diagnosis[] = {"RAM / pila", "Flash margen", "Ajustes inicio", "Pantalla", "Teclado", "microSD", "NVS"};
    if (page_ == pages || row < 0 || row >= row_count()) return "";
    if (page_ == 3) return diagnosis[row];
    if (page_ == 2) return health[row];
    if (page_ == 0) {
        if (source_ == Source::windows) {
            switch (row) {
            case 0: return "RAM host total";
            case 1: return "RAM host libre";
            case 4: return "Actividad host";
            case 5: return "Version sim.";
            case 6: return "microSD demo";
            default: break;
            }
        } else if (source_ == Source::cardputer) {
            if (row == 0) return "Heap int total";
            if (row == 1) return "Heap int libre";
            if (row == 5) return "Firmware";
        }
        return base[row];
    }
    if (!row && source_ == Source::windows) return "SD demo libre";
    return second[row];
}

} // namespace basalt
