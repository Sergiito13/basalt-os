#pragma once

#include "basalt/boot_diagnostics.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>

namespace basalt {

enum class EventLevel : char { info = 'I', warning = 'W', error = 'E' };
enum class EventCode : std::uint8_t {
    boot, simulated_boot, reset_software, reset_watchdog, reset_panic, reset_brownout,
    nvs_failed, configuration_warning, configuration_failed, memory_warning, memory_failed,
    flash_warning, flash_failed, lcd_init, lcd_transfer, keyboard_init, keyboard_io,
    keyboard_lost, cleanup_pending, session_ready, sd_ready, sd_unavailable, sd_failed,
    degraded_sd, recovered_sd, degraded_ram, recovered_ram, degraded_wifi, recovered_wifi,
    boot_interrupted, safe_boot_restored, app_step_overrun, app_cancel_requested, app_finished, app_failed,
    saver_enabled, saver_disabled, settings_saved, sessions_busy
};

struct EventDescription {
    EventLevel level;
    const char *text;
};

constexpr EventDescription describe(EventCode code) noexcept {
    using L = EventLevel;
    switch (code) {
    case EventCode::boot: return {L::info, "Inicio"};
    case EventCode::simulated_boot: return {L::info, "Inicio SIM"};
    case EventCode::reset_software: return {L::info, "Reinicio SW"};
    case EventCode::reset_watchdog: return {L::error, "Reset watchdog"};
    case EventCode::reset_panic: return {L::error, "Reset excepcion"};
    case EventCode::reset_brownout: return {L::error, "Reset voltaje"};
    case EventCode::nvs_failed: return {L::error, "NVS no disponible"};
    case EventCode::configuration_warning: return {L::warning, "Ajustes antiguos"};
    case EventCode::configuration_failed: return {L::error, "Ajustes invalidos"};
    case EventCode::memory_warning: return {L::warning, "RAM/pila baja"};
    case EventCode::memory_failed: return {L::error, "RAM/pila critica"};
    case EventCode::flash_warning: return {L::warning, "Flash margen bajo"};
    case EventCode::flash_failed: return {L::error, "Flash invalida"};
    case EventCode::lcd_init: return {L::error, "Inicio pantalla"};
    case EventCode::lcd_transfer: return {L::error, "Transferencia LCD"};
    case EventCode::keyboard_init: return {L::error, "Inicio teclado"};
    case EventCode::keyboard_io: return {L::error, "E/S teclado"};
    case EventCode::keyboard_lost: return {L::error, "Teclado perdido"};
    case EventCode::cleanup_pending: return {L::warning, "Cierre pendiente"};
    case EventCode::session_ready: return {L::info, "Sesion lista"};
    case EventCode::sd_ready: return {L::info, "microSD lista"};
    case EventCode::sd_unavailable: return {L::warning, "microSD no lista"};
    case EventCode::sd_failed: return {L::error, "Fallo microSD"};
    case EventCode::degraded_sd: return {L::warning, "Degradado SD"};
    case EventCode::recovered_sd: return {L::info, "SD recuperada"};
    case EventCode::degraded_ram: return {L::warning, "Degradado RAM"};
    case EventCode::recovered_ram: return {L::info, "RAM recuperada"};
    case EventCode::degraded_wifi: return {L::warning, "Degradado RED"};
    case EventCode::recovered_wifi: return {L::info, "RED recuperada"};
    case EventCode::boot_interrupted: return {L::warning, "Inicio interrumpido"};
    case EventCode::safe_boot_restored: return {L::info, "Ajustes recuperados"};
    case EventCode::app_step_overrun: return {L::warning, "App paso >50ms"};
    case EventCode::app_cancel_requested: return {L::info, "App cancelar"};
    case EventCode::app_finished: return {L::info, "App finalizada"};
    case EventCode::app_failed: return {L::error, "App fallo"};
    case EventCode::saver_enabled: return {L::info, "Ahorro activo"};
    case EventCode::saver_disabled: return {L::info, "Ahorro inactivo"};
    case EventCode::settings_saved: return {L::info, "Ajustes guardados"};
    case EventCode::sessions_busy: return {L::warning, "Cierra tarea"};
    }
    return {L::warning, "Evento desconocido"};
}

struct SystemEvent {
    std::uint32_t seconds = 0;
    EventCode code = EventCode::boot;
};

// Single runtime owner; fixed, typed records, no arbitrary payloads or IO.
class EventLog {
  public:
    static constexpr std::size_t capacity = 32;
    explicit constexpr EventLog(std::uint64_t origin_ms = 0) noexcept : origin_ms_(origin_ms) {}

    void record(EventCode code, std::uint64_t now_ms) noexcept {
        const auto elapsed = now_ms >= origin_ms_ ? (now_ms - origin_ms_) / 1000 : 0;
        constexpr auto max = std::numeric_limits<std::uint32_t>::max();
        entries_[next_] = {static_cast<std::uint32_t>(elapsed > max ? max : elapsed), code};
        next_ = (next_ + 1) % capacity;
        if (size_ < capacity) ++size_;
        else if (overwritten_ < max) ++overwritten_;
        ++revision_; // change token, not a persistent event identifier
    }
    std::size_t size() const noexcept { return size_; }
    std::uint32_t overwritten() const noexcept { return overwritten_; }
    std::uint32_t revision() const noexcept { return revision_; }
    std::optional<SystemEvent> newest(std::size_t offset) const noexcept {
        if (offset >= size_) return {};
        return entries_[(next_ + capacity - 1 - offset) % capacity];
    }
    void observe_boot(const BootDiagnostics &d, std::uint64_t now_ms) noexcept {
        observe(d.memory, EventCode::memory_warning, EventCode::memory_failed, now_ms);
        observe(d.flash, EventCode::flash_warning, EventCode::flash_failed, now_ms);
        observe(configuration_status(d.configuration), EventCode::configuration_warning,
                EventCode::configuration_failed, now_ms);
    }
    void observe_memory(CheckState before, CheckState after, std::uint64_t now_ms) noexcept {
        if (before != after) observe(after, EventCode::memory_warning, EventCode::memory_failed, now_ms);
    }
    void observe_media(MediaDiagnostic before, MediaDiagnostic after, std::uint64_t now_ms) noexcept {
        if (before == after) return;
        switch (after) {
        case MediaDiagnostic::ready: record(EventCode::sd_ready, now_ms); break;
        case MediaDiagnostic::mount_unavailable: record(EventCode::sd_unavailable, now_ms); break;
        case MediaDiagnostic::metadata_fault: record(EventCode::sd_failed, now_ms); break;
        default: break;
        }
    }

  private:
    void observe(CheckState state, EventCode warning, EventCode failed, std::uint64_t now_ms) noexcept {
        if (state == CheckState::warning) record(warning, now_ms);
        if (state == CheckState::failed) record(failed, now_ms);
    }
    std::array<SystemEvent, capacity> entries_{};
    std::uint64_t origin_ms_;
    std::size_t next_ = 0, size_ = 0;
    std::uint32_t overwritten_ = 0, revision_ = 0;
};

static_assert(sizeof(EventLog) <= 320);
inline void format_event(char *out, std::size_t size, SystemEvent event) noexcept {
    const auto description = describe(event.code);
    std::snprintf(out, size, "+%lus %c %s", static_cast<unsigned long>(event.seconds),
                  static_cast<char>(description.level), description.text);
}

} // namespace basalt
