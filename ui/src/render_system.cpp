#include "render_internal.hpp"
#include "basalt/system_identity.hpp"
#include "basalt/lock_flow.hpp"

#include <cstdio>
#include <cstring>
#include <iterator>

namespace basalt::render_detail {

void net_diag_screen(const Row& row, const UiState& state) noexcept {
    row.fill(0, row.y, screen_width, 1, row.theme.background);
    const auto *snapshot = state.net_diagnostic;
    if (!snapshot) return;
    text(row, 8, 8, "BasaltOS / RED", row.theme.text);
    if (snapshot->simulated) text(row, 183, 8, "SIMULADO", row.highlight);
    row.fill(4, 20, 232, 1, row.highlight);
    text(row, 8, 27, "Diagnostico de red", row.highlight);
    if (state.net_help) {
        text(row, 8, 46, "Lee solo el estado local.", row.theme.text);
        text(row, 8, 62, "No envia paquetes.", row.theme.text);
        text(row, 8, 78, "IP, puerta y DNS configurados", row.theme.text);
        text(row, 8, 90, "no prueban acceso a Internet.", row.theme.text);
    } else {
        static constexpr const char *names[] = {"Wi-Fi", "IP", "Gateway", "DNS"};
        static constexpr const char *present[] = {"Conectado", "Asignada", "Configurado", "Configurado"};
        static constexpr const char *absent[] = {"Sin conexion", "Sin IP", "Sin gateway", "Sin DNS"};
        for (int i = 0; i < 4; ++i) {
            const int y = 44 + 17 * i;
            const auto v = snapshot->states[i];
            text(row, 12, y, names[i], row.theme.text);
            text(row, 106, y, v == NetState::present ? present[i] : v == NetState::absent ?
                absent[i] : v == NetState::error ? "Error de lectura" : "No disponible",
                v == NetState::present ? row.theme.text : v == NetState::error ? row.theme.danger : row.theme.soft_text);
            row.fill(8, y + 11, 224, 1, row.theme.border);
        }
    }
    if (state.wifi_from_red || state.ble_from_red) {
        row.fill(8, 117, 224, 1, row.theme.text);
        key_hint(row, 10, "OK", "Repetir", row.highlight, row.theme.text, 122, 6);
        if (state.wifi_from_red)
            key_hint(row, 83, state.physical_keyboard ? "Fn+2" : "F2", "Wi-Fi", row.highlight, row.theme.text, 122, 6);
        if (state.ble_from_red)
            key_hint(row, 135, state.physical_keyboard ? "Fn+3" : "F3", "BLE", row.highlight, row.theme.text, 122, 6);
        key_hint(row, 179, state.physical_keyboard ? "Fn+`" : "ESC", "Volver", row.highlight, row.theme.text, 122, 6);
    } else {
        key_hint(row, 4, "ENTER", "Repetir");
        key_hint(row, 98, state.physical_keyboard ? "Fn+`" : "ESC", "Salir");
        key_hint(row, 172, state.physical_keyboard ? "Fn+1" : "F1", "Ayuda");
    }
}

namespace {
void event_rows(const Row &row, const EventLog &log) noexcept {
    const auto top = monitor_layout::row_top(0);
    if (row.y >= top && row.y < top + 8) {
        char summary[35]{};
        std::snprintf(summary, sizeof summary, "RAM %zu/32 | Perdidos %lu", log.size(),
                      static_cast<unsigned long>(log.overwritten()));
        text(row, 8, top, summary, row.theme.muted);
    }
    if (!log.size()) text(row, 8, monitor_layout::row_top(1), "Sin eventos", row.theme.text);
    for (int i = 0; i < ResourceMonitor::rows - 1; ++i) {
        const auto event = log.newest(static_cast<std::size_t>(i));
        if (!event) break;
        // Format only rows intersecting the glyphs, not every LCD scanline.
        const auto y = monitor_layout::row_top(i + 1);
        if (row.y < y || row.y >= y + 8) continue;
        char line[35]{};
        format_event(line, sizeof line, *event);
        const auto level = describe(event->code).level;
        text(row, 8, y, line, level == EventLevel::error ? row.theme.danger :
             level == EventLevel::warning ? row.highlight : row.theme.text);
    }
}
} // namespace

namespace {
void hardware_screen(const Row &row, const UiState &state, const ResourceMonitor &monitor) noexcept {
    const auto step = monitor.hardware_step();
    const auto *back = state.physical_keyboard ? "Fn+\x60" : "ESC";
    const auto *skip = state.physical_keyboard ? "Fn+1" : "F1";
    const auto *failed = state.physical_keyboard ? "Fn+2" : "F2";
    text(row, 8, 8, monitor.hardware_simulated() ? "Autocomprobacion SIM" : "Autocomprobacion local", row.highlight);
    row.fill(4, 22, 232, 1, row.theme.border);
    if (step == HardwareStep::overview || step == HardwareStep::results) {
        static constexpr const char *labels[]{"LCD transf.", "Teclado init.", "microSD", "Bateria (mV)"};
        for (int i = 0; i < 4; ++i) {
            const int y = monitor_layout::row_top(i);
            text(row, 8, y, labels[i], row.theme.muted);
            text(row, 102, y, monitor.hardware_value(i), row.theme.text);
        }
        if (step == HardwareStep::results) {
            text(row, 8, monitor_layout::row_top(4), "Colores LCD", row.theme.muted);
            text(row, 102, monitor_layout::row_top(4), monitor.hardware_result(monitor.pixel_result()), row.theme.text);
            text(row, 8, monitor_layout::row_top(5), "4 direcciones", row.theme.muted);
            text(row, 102, monitor_layout::row_top(5), monitor.hardware_result(monitor.key_result()), row.theme.text);
        } else {
            text(row, 8, monitor_layout::row_top(4), "Sin escritura ni prueba de salud.", row.theme.muted);
            text(row, 8, monitor_layout::row_top(5), "Comprueba colores y 4 teclas.", row.theme.text);
            key_hint(row, 8, "OK", "Empezar");
        }
        text(row, 8, 105, "Bateria: lectura, no salud.", row.theme.muted);
    } else if (step == HardwareStep::keys) {
        text(row, 8, 30, "Pulsa las cuatro direcciones", row.theme.text);
        static constexpr const char *names[]{"Arriba", "Abajo", "Izquierda", "Derecha"};
        for (int i = 0; i < 4; ++i) {
            const int y = 44 + i * 13;
            const bool seen = (monitor.hardware_keys() & (1u << i)) != 0;
            text(row, 18, y, names[i], row.theme.muted);
            text(row, 108, y, seen ? "Recibida" : "Pendiente", seen ? rgb(98, 215, 132) : row.theme.text);
        }
        text(row, 8, 100, monitor.hardware_keys() == 15 ? "OK confirma" : "OK al recibir las cuatro", row.theme.text);
    } else {
        static constexpr Color colors[]{rgb(255, 0, 0), rgb(0, 255, 0), rgb(0, 0, 255), rgb(255, 255, 255), rgb(0, 0, 0)};
        static constexpr const char *names[]{"Rojo", "Verde", "Azul", "Blanco", "Negro"};
        const auto index = static_cast<unsigned>(step) - static_cast<unsigned>(HardwareStep::red);
        text(row, 8, 27, names[index], row.theme.text);
        row.fill(4, 39, 232, 62, row.theme.border);
        row.fill(5, 40, 230, 60, colors[index]);
        text(row, 8, 105, "Color uniforme? OK si correcto", row.theme.muted);
    }
    row.fill(4, 117, 232, 1, row.theme.border);
    if (step >= HardwareStep::red && step <= HardwareStep::keys) {
        key_hint(row, 8, skip, "Omitir");
        key_hint(row, 78, failed, "Fallo");
    }
    key_hint(row, 155, back, "Volver");
}
} // namespace

namespace {
void storage_rows(const Row &row, const StorageManager &storage) noexcept {
    using State = StorageManager::State;
    static constexpr const char *labels[]{"Estado", "Total", "Libre", "Usado", "Acceso", "Accion", "Aviso"};
    const auto state = storage.state();
    for (int i = 0; i < ResourceMonitor::rows; ++i) {
        const int y = monitor_layout::row_top(i);
        if (row.y < y || row.y >= y + 8) continue;
        text(row, 8, y, labels[i], row.theme.muted);
        const char *value = "No disponible";
        ResourceMonitor::Value number{};
        if (i == 0) {
            switch (state) {
            case State::mounted: value = "Montada"; break;
            case State::unavailable: value = "No montada"; break;
            case State::ejected: value = "Expulsada"; break;
            case State::cleanup_pending: value = "Desmontaje pendiente"; break;
            case State::unsupported: break;
            }
        } else if (i >= 1 && i <= 3 && storage.valid()) {
            const auto space = storage.space();
            const auto amount = i == 1 ? space.total : i == 2 ? space.free : space.total - space.free;
            ResourceMonitor::format_bytes(number, amount);
            value = number.data();
        } else if (i == 4) {
            value = storage.simulated() ? "RAM demo" : storage.write_armed() ? "1 permiso / 30s max" : "Solo lectura";
        } else if (i == 5 && storage.allowed()) {
            value = storage.arming() ? "F3 conf. escritura" : storage.confirming() ? "OK para expulsar" : state == State::mounted ? "OK expulsar" :
                state == State::cleanup_pending ? "OK reintentar" : "OK conectar";
        } else if (i == 5) {
            value = "Cierra espacio trabajo";
        } else if (i == 6) {
            value = state == State::cleanup_pending ? "NO extraer tarjeta" : state == State::ejected ? "Extraccion permitida" :
                storage.result() != Card::Error::none ? "Operacion fallida" : storage.confirming() || storage.arming() ? "ESC cancelar" :
                storage.write_armed() ? "Solo accion elegida" : "-";
            if (storage.write_supported() && !storage.confirming() && storage.result()==Card::Error::none) {
                switch (storage.scope()) {
                case Card::WriteScope::mkdir: value = "< Carpeta >"; break;
                case Card::WriteScope::touch: value = "< Archivo vacio >"; break;
                case Card::WriteScope::note: value = "< Nota nueva >"; break;
                case Card::WriteScope::report: value = "< Informe >"; break;
                default: break;
                }
            }
        }
        text(row, 102, y, value, state == State::cleanup_pending ? row.theme.danger : row.theme.text);
    }
}
void storage_screen(const Row &row, const UiState &state, const StorageManager &storage) noexcept {
    text(row, 8, 10, storage.simulated() ? "Almacenamiento SIM" : "Almacenamiento microSD", row.highlight);
    row.fill(4, 25, 232, 1, row.theme.border);
    storage_rows(row, storage);
    row.fill(4, 117, 232, 1, row.theme.border);
    key_hint(row, 8, "OK", "Accion");
    if (storage.write_supported()) key_hint(row, 80, state.physical_keyboard ? "Fn+3" : "F3", storage.write_armed() ? "Desarmar" : "Armar");
    key_hint(row, storage.write_supported() ? 166 : 145, state.physical_keyboard ? "Fn+`" : "ESC", "Volver");
}
} // namespace

void capability_screen(const Row &row, const UiState &state) noexcept {
    text(row, 8, 10, "Capacidades hardware", row.highlight);
    row.fill(4, 25, 232, 1, row.theme.border);
    for (int i = 0; i < HardwareCapabilities::count; ++i) {
        const auto value = state.hardware_capabilities ? state.hardware_capabilities->state(static_cast<HardwareCapability>(i)) :
            CapabilityState::unknown;
        const int y = monitor_layout::row_top(i);
        text(row, 8, y, capability_label(i), row.theme.muted);
        const auto color = value == CapabilityState::failed ? row.theme.danger :
            value == CapabilityState::observed ? rgb(98,215,132) :
            value == CapabilityState::simulated ? row.highlight : row.theme.text;
        text(row, 102, y, capability_text(value), color);
    }
    row.fill(4, 117, 232, 1, row.theme.border);
    key_hint(row, 8, state.physical_keyboard ? "Fn+\x60" : "ESC", "Volver");
}

namespace {
void support_screen(const Row &row, const UiState &state, const ResourceMonitor &monitor) noexcept {
    text(row, 8, 10, "Informe de soporte RAM", row.highlight);
    static_assert(ResourceMonitor::report_pages == 4);
    static constexpr const char *pages[]{"1/4", "2/4", "3/4", "4/4"};
    text(row, 208, 10, pages[monitor.report_page()], row.theme.muted);
    row.fill(4, 25, 232, 1, row.theme.border);
    for (int i = 0; i < ResourceMonitor::rows; ++i) {
        const int y = monitor_layout::row_top(i);
        if (row.y < y || row.y >= y + 8) continue;
        ResourceMonitor::ReportLine line{};
        monitor.report_line(monitor.report_page() * ResourceMonitor::rows + i, state.hardware_capabilities, line);
        text(row, 8, y, line.data(), row.theme.text);
    }
    row.fill(4, 117, 232, 1, row.theme.border);
    key_hint(row, 8, state.physical_keyboard ? "Fn+^v" : "^v", "Pagina");
    if (state.storage && state.storage->write_supported()) {
        if (state.storage->report_attempted()) {
            const auto name = Card::copy_path(Card::CopyKind::report, state.storage->report_number());
            text(row, 8, 18, state.storage->report_number() ? name.data() : "Fallo: copia no validada", row.theme.muted);
        } else key_hint(row, 90, state.physical_keyboard ? "Fn+2" : "F2", state.storage->write_armed(Card::WriteScope::report) ? "Exportar" : "SD RO");
    }
    key_hint(row, state.storage && state.storage->write_supported() ? 166 : 145, state.physical_keyboard ? "Fn+\x60" : "ESC", "Volver");
}
} // namespace
void sensor_screen(const Row &row,const UiState &state) noexcept {
    const auto *sensor=state.sensors;
    launcher_header(row,sensor && sensor->simulated());
    text(row,8,17,"Sensores",row.theme.text,2);
    text(row,135,20,sensor&&sensor->simulated()?"SIMULADO":"BMI270 / ADV",row.highlight);
    row.fill(5,35,230,1,row.theme.border);
    if (!sensor) return;
    const auto status=sensor->status();
    const auto *label=status==SensorStatus::idle?"Listo - OK iniciar":
        status==SensorStatus::starting?"Iniciando / esperando":
        status==SensorStatus::live?"En vivo - hasta 4 Hz":
        status==SensorStatus::unavailable?"Sensor no detectado":"Fallo de lectura/cierre";
    text(row,8,40,label,status==SensorStatus::failed?row.theme.danger:row.highlight);
    text(row,78,56,"X",row.theme.muted);
    text(row,138,56,"Y",row.theme.muted);
    text(row,198,56,"Z",row.theme.muted);
    text(row,8,68,"Acc mg",row.theme.text);
    text(row,8,81,"Giro d/s",row.theme.text);
    if (sensor->sample()) {
        const auto &s=*sensor->sample();
        for(unsigned i=0;i<3;++i) {
            char v[14]{};
            std::snprintf(v,sizeof v,"%+ld",static_cast<long>(s.accel_mg[i]));
            text(row,68+60*static_cast<int>(i),68,v,row.theme.text);
            const auto rate=s.gyro_mdps[i]/100;
            const auto absolute=rate<0?-rate:rate;
            std::snprintf(v,sizeof v,"%c%ld.%ld",rate<0?'-':'+',static_cast<long>(absolute/10),
                          static_cast<long>(absolute%10));
            text(row,68+60*static_cast<int>(i),81,v,row.theme.text);
        }
        if(row.y>=95&&row.y<103) {
            const auto tilt=sensor->tilt();
            char line[39]{};
            if(tilt.valid) std::snprintf(line,sizeof line,"Incl. est. R:%+d P:%+d deg",tilt.roll,tilt.pitch);
            else std::snprintf(line,sizeof line,"Incl. no fiable / movimiento");
            text(row,8,95,line,row.theme.muted);
        }
    } else {
        for(int i=0;i<3;++i) {
            text(row,78+i*60,68,"--",row.theme.subdued);
            text(row,78+i*60,81,"--",row.theme.subdued);
        }
        text(row,8,95,"Sin muestras / max. 30 s",row.theme.muted);
    }
    text(row,8,106,"Ejes sensor; sin rumbo",row.theme.subdued);
    row.fill(4,117,232,1,row.theme.border);
    key_hint(row,8,"OK",status==SensorStatus::live||status==SensorStatus::starting?"Detener":"Medir");
    key_hint(row,150,state.physical_keyboard?"Fn+`":"ESC","Volver");
}

void monitor_screen(const Row &row, const UiState &state) noexcept {
    row.fill(0, row.y, screen_width, 1, row.theme.background);
    const auto *monitor = state.monitor;
    if (!monitor) return;
    if (monitor->report_open()) return support_screen(row, state, *monitor);
    if (state.storage && state.storage->active()) return storage_screen(row, state, *state.storage);
    if (monitor->hardware_step() != HardwareStep::off) return hardware_screen(row, state, *monitor);
    if (monitor->capabilities_open()) return capability_screen(row, state);
    const auto event_page = monitor->page() == ResourceMonitor::pages;
    static constexpr const char *degraded_titles[]{"", "Degradado: SD", "Degradado: RAM",
        "Degradado: SD RAM", "Degradado: RED", "Degradado: SD RED",
        "Degradado: RAM RED", "Degradado: SD RAM RED"};
    if (monitor->page() == 0 && state.degraded.active())
        text(row, 8, 10, degraded_titles[state.degraded.mask()], row.theme.danger);
    else text(row, 8, 10, event_page ? "Registro de eventos" :
         monitor->page() == 3 ? "Diagnosticos del sistema" : monitor->title(), row.highlight);
    static_assert(ResourceMonitor::pages == 4);
    static constexpr const char *pages[]{"1/4", "2/4", "3/4", "4/4"};
    static constexpr const char *with_events[]{"1/5", "2/5", "3/5", "4/5", "5/5"};
    text(row, 208, 10, monitor->events() ? with_events[monitor->page()] : pages[monitor->page()], row.theme.muted);
    row.fill(4, 25, 232, 1, row.theme.border);
    if (event_page && monitor->events()) event_rows(row, *monitor->events());
    else for (int i = 0; i < monitor->row_count(); ++i) {
        const int y = monitor_layout::row_top(i);
        text(row, 8, y, monitor->label(i), row.theme.muted);
        const auto *value = monitor->value(i);
        const auto check = monitor->page() == 3 ? monitor->diagnostic_state(i) : CheckState::unknown;
        const auto color = check == CheckState::failed || std::strcmp(value, "Critico") == 0 ? row.theme.danger :
            check == CheckState::warning || std::strcmp(value, "Bajo") == 0 ? row.highlight :
            check == CheckState::ok ? rgb(98, 215, 132) :
            std::strcmp(value, "No disponible") == 0 ? row.theme.subdued : row.theme.text;
        if (monitor->page() == 3 && i == 1 && monitor->diagnostics() && monitor->diagnostics()->flash_known) {
            char margin[24]{};
            std::snprintf(margin, sizeof margin, "%s %lu KiB", value,
                static_cast<unsigned long>(monitor->diagnostics()->flash_kib));
            text(row, 102, y, margin, color);
        } else text(row, 102, y, value, color);
    }
    if (monitor->page() == 2) {
        const auto state_memory = state.app_memory_state;
        const bool limited = state_memory == AppMemoryState::limited ||
                             state_memory == AppMemoryState::unknown_limited;
        text(row, 8, monitor_layout::row_top(4), "Apps fijas: 0 B extra", row.theme.muted);
        text(row, 8, monitor_layout::row_top(5), "Docs est.: 24 KiB", row.theme.muted);
        const auto *source = monitor->source() == ResourceMonitor::Source::cardputer ? "ADV" :
            monitor->source() == ResourceMonitor::Source::windows ? "SIM" : "N/D";
        char label[35]{};
        const auto *admission = state_memory == AppMemoryState::unknown ? "N/D" :
            state_memory == AppMemoryState::unknown_limited ? "Limitada N/D" :
            limited ? "Limitada" : "Libre";
        std::snprintf(label, sizeof label, "Docs %s: %s", source, admission);
        text(row, 8, monitor_layout::row_top(6), label, limited ? row.theme.danger : row.theme.text);
    }
    row.fill(4, 117, 232, 1, row.theme.border);
    if (monitor->page() == 3) {
        key_hint(row, 4, state.physical_keyboard ? "Fn+^v" : "^v", "Pag");
        if (!state.safe_boot && state.recovery_fault == RecoveryFault::none)
            key_hint(row, 68, state.physical_keyboard ? "Fn+1" : "F1", "Test");
        if (state.sensors_available) {
            key_hint(row, 115, state.physical_keyboard ? "Fn+2" : "F2", "Cap",row.highlight,row.theme.text,122,3);
            key_hint(row, 161, state.physical_keyboard ? "Fn+3" : "F3", "IMU",row.highlight,row.theme.text,122,3);
        } else key_hint(row, 135, state.physical_keyboard ? "Fn+2" : "F2", "Cap");
        key_hint(row, 203, state.physical_keyboard ? "Fn+\x60" : "ESC", "");
        return;
    }
    if (monitor->active() && monitor->page() == 0) {
        key_hint(row, 4, state.physical_keyboard ? "Fn+^v" : "^v", "Pag");
        key_hint(row, 72, state.physical_keyboard ? "Fn+1" : "F1", "Informe");
        key_hint(row, 203, state.physical_keyboard ? "Fn+\x60" : "ESC", "");
        return;
    }
    key_hint(row, 8, state.physical_keyboard ? "Fn+^v" : "^v", "Pagina");
    if (monitor->page() == 1 && state.storage && state.storage->supported() && !state.safe_boot && state.recovery_fault == RecoveryFault::none)
        key_hint(row, 86, state.physical_keyboard ? "Fn+2" : "F2", "SD");
    key_hint(row, 145, state.physical_keyboard ? "Fn+`" : "ESC", "Volver");
}

void files_screen(const Row& row, const UiState& state) noexcept {
    launcher_header(row, state.menu_demo_status);
    const auto *files = state.files;
    if (!files) return;
    text(row, 8, 19, "Archivos", row.highlight);
    text(row, 8, 30, files->path(), row.theme.text);
    if (files->error() != Card::Error::none) {
        using Error = Card::Error;
        const auto error = files->error();
        text(row, 8, 54, error == Error::missing ? "Sin tarjeta SD"
                       : error == Error::binary ? "Archivo no es texto legible"
                       : "No se puede leer esta ruta", row.theme.danger);
    } else if (files->reading()) {
        text(row, 8, 45, files->selected_name(), row.highlight);
        int y = 55;
        for (const auto& line : files->preview()) {
            text(row, 8, y, line.data(), row.theme.text);
            y += 11;
        }
    } else if (files->empty()) {
        text(row, 8, 54, "Directorio vacio", row.theme.neutral_text);
    } else {
        for (int i = 0; i < FileBrowser::rows; ++i) {
            const auto& line = files->lines()[i];
            if (!line.name[0]) break;
            const int y = 44 + i * 11;
            if (i == files->selected()) outline(row, {5, y - 2, 235, y + 9}, row.highlight);
            text(row, 10, y, line.directory ? "/" : " ", row.theme.neutral_text);
            text(row, 22, y, line.name.data(), row.theme.text);
        }
    }
    row.fill(4, 119, 232, 1, row.theme.text);
    key_hint(row, 8, "ENTER", "Abrir");
    key_hint(row, 87, "BACK", "Subir");
    key_hint(row, 170, state.physical_keyboard ? "Fn+`" : "ESC", "Volver");
}

void draw_reset_confirmation(const Row &row, const UiState &state) noexcept {
    const bool recovered = state.recovery_fault == RecoveryFault::settings_recovered;
    text(row, 120, 48, recovered ? "Restaurar copia valida?" : "Restablecer ajustes?", row.theme.text, 1, true);
    text(row, 120, 68, recovered ? "Se reemplaza el registro danado." : "Vuelven los valores de fabrica.", row.theme.muted, 1, true);
    text(row, 120, 84, "Conserva PIN, historial y microSD.", row.theme.muted, 1, true);
    key_hint(row, 8, "OK", recovered ? "Restaurar" : "Restablecer", row.highlight, row.theme.text, 122);
    key_hint(row, 149, state.physical_keyboard ? "Fn+`" : "ESC", "Cancelar", row.highlight, row.theme.text, 122);
}

void recovery_screen(const Row &row, const UiState &state) noexcept {
    launcher_header(row, state.menu_demo_status);
    text(row, 10, 21, "Recuperacion", row.theme.text, 2);
    row.fill(8, 117, 224, 1, row.theme.text);
    if (state.reset_settings_notice == ResetSettingsNotice::confirm) {
        draw_reset_confirmation(row, state);
        return;
    }
    const char *fault = "Diagnostico local";
    const char *detail = "Vuelve para seguir usando BasaltOS.";
    switch (state.recovery_fault) {
    case RecoveryFault::settings_invalid:
        fault = "Ajustes no validos";
        detail = "Usando ajustes de fabrica en RAM.";
        break;
    case RecoveryFault::settings_recovered:
        fault = "Copia anterior recuperada";
        detail = "Ajustes en RAM. Falta restaurar.";
        break;
    case RecoveryFault::settings_io:
        fault = "No se pudo leer Ajustes";
        detail = "Usando ajustes de fabrica en RAM.";
        break;
    case RecoveryFault::stopwatch:
        fault = "No se puede abrir Cronometro";
        detail = "Reloj del sistema no disponible.";
        break;
    case RecoveryFault::wifi:
        fault = "No se puede abrir Wi-Fi";
        detail = "No se pudo iniciar el escaneo.";
        break;
    case RecoveryFault::boot_interrupted:
        fault = "Inicio interrumpido";
        detail = "Ajustes seguros temporales en RAM.";
        break;
    case RecoveryFault::none: break;
    }
    if (state.reset_settings_notice == ResetSettingsNotice::restored &&
        (state.recovery_fault == RecoveryFault::settings_invalid || state.recovery_fault == RecoveryFault::settings_io ||
         state.recovery_fault == RecoveryFault::settings_recovered)) {
        fault = state.recovery_fault == RecoveryFault::settings_recovered ? "Copia restaurada" : "Ajustes restablecidos";
        detail = "Guardados en el dispositivo.";
    }
    text(row, 120, 48, fault, row.theme.text, 1, true);
    text(row, 120, 69, detail, row.theme.muted, 1, true);
    if (state.reset_settings_notice == ResetSettingsNotice::failed)
        text(row, 120, 91, "No se pudo guardar. Sin cambios.", row.theme.danger, 1, true);
    if (state.reset_settings_notice == ResetSettingsNotice::restored &&
        (state.recovery_fault == RecoveryFault::stopwatch || state.recovery_fault == RecoveryFault::wifi))
        text(row, 120, 91, "Ajustes restablecidos.", row.theme.muted, 1, true);
    key_hint(row, 8, "OK", "Diagnostico", row.highlight, row.theme.text, 122);
    if (state.recovery_fault == RecoveryFault::boot_interrupted && state.safe_boot)
        key_hint(row, 83, state.physical_keyboard ? "Fn+1" : "F1", "Original", row.highlight, row.theme.text, 122);
    else if (state.recovery_can_reset)
        key_hint(row, 83, state.physical_keyboard ? "Fn+2" : "F2", state.recovery_fault == RecoveryFault::settings_recovered ? "Restaurar" : "Restablecer", row.highlight, row.theme.text, 122);
    key_hint(row, 175, state.physical_keyboard ? "Fn+`" : "ESC", "Volver", row.highlight, row.theme.text, 122);
}

void settings_screen(const Row &row, const UiState &state, bool info) noexcept {
    const auto highlight = row.highlight;
    launcher_header(row, state.menu_demo_status);
    text(row, 10, 21, info ? "Sistema" : "Ajustes", row.theme.text, 2);
    row.fill(8, 117, 224, 1, row.theme.text);
    if (info) {
        if (state.reset_settings_notice == ResetSettingsNotice::confirm) {
            draw_reset_confirmation(row, state);
            return;
        }
        char version[24]{};
        const auto host = system_identity().version;
        if (state.firmware_version && *state.firmware_version) {
            std::snprintf(version, sizeof version, "%.20s", state.firmware_version);
        } else {
            std::snprintf(version, sizeof version, "%.*s", static_cast<int>(std::min<std::size_t>(20, host.size())), host.data());
        }
        const char *names[] = {"Firmware", "Dispositivo", "microSD"};
        const char *values[] = {version, state.menu_demo_status ? "Simulador" : "Cardputer ADV",
            state.settings_sd_available ? (state.menu_demo_status ? "Simulada" : "Solo lectura") : "Sin montar"};
        for (int i = 0; i < 3; ++i) {
            const int y = 46 + i * 19;
            text(row, 14, y, names[i], row.theme.text);
            text(row, 111, y, values[i], row.theme.muted);
            if (i < 2) row.fill(12, y + 12, 216, 1, row.theme.border);
        }
        const auto notice = state.reset_settings_notice;
        description(row, 14, 105, notice == ResetSettingsNotice::restored ? "Ajustes restablecidos" :
            notice == ResetSettingsNotice::failed ? "No se pudo guardar. Sin cambios." :
            state.safe_boot ? "Ajustes temporales: Recuperar" : "Memoria, microSD y bateria en vivo", notice == ResetSettingsNotice::failed ? row.theme.danger : row.theme.muted);
        key_hint(row, 8, "OK", "Diagnostico", highlight, row.theme.text, 122);
        if (state.safe_boot)
            key_hint(row, 83, state.physical_keyboard ? "Fn+1" : "F1", "Recuperar", highlight, row.theme.text, 122);
        else key_hint(row, 83, state.physical_keyboard ? "Fn+2" : "F2", "Restablecer", highlight, row.theme.text, 122);
    } else {
        const int accent_id = std::clamp(state.accent_index, 0, system_accent_count - 1);
        const int selected = std::clamp(state.settings_selection, 0, settings_row_count - 1);
        char value[22]{};
        char color[22]{};
        std::snprintf(value, sizeof value, "< %d%% >", state.settings_brightness);
        std::snprintf(color, sizeof color, "< %s >", system_accent_names[accent_id]);
        const char *names[] = {"Brillo", "Color de acento", "Sistema", "Restaurar aspecto",
                               "Apagar pantalla", "Atenuar antes", "Repetir flechas", "Prueba de teclas",
                               "Orden de Apps", "Al desbloquear", "Bateria", "Terminal", "Seguridad"};
        char timeout[20]{};
        const int timeout_index = std::clamp(static_cast<int>(state.display_timeout), 0, display_timeout_count - 1);
        std::snprintf(timeout, sizeof timeout, "< %s >", display_timeout_labels[timeout_index]);
        char repeat[22]{};
        const int repeat_index = std::clamp(static_cast<int>(state.key_repeat), 0, key_repeat_count - 1);
        std::snprintf(repeat, sizeof repeat, "< %s >", key_repeat_labels[repeat_index]);
        constexpr const char *destinations[] = {"< Men\xc3\xba principal >", "< Terminal >", "< Apps >"};
        static_assert(std::size(destinations) == static_cast<int>(UnlockDestination::count));
        const int destination = std::clamp(static_cast<int>(state.unlock_destination), 0,
                                           static_cast<int>(std::size(destinations)) - 1);
        constexpr const char *orders[] = {"< Original >", "< A-Z >", "< Favoritas >"};
        static_assert(std::size(orders) == static_cast<int>(AppOrder::count));
        const int order = std::clamp(static_cast<int>(state.app_order), 0, static_cast<int>(AppOrder::count) - 1);
        const char *values[] = {value, color, ">", "OK", timeout,
                               !timeout_index ? "No aplica" : state.dim_before_off ? "< Si >" : "< No >",
                               repeat, ">", orders[order], destinations[destination], ">", ">", ">"};
        static_assert(std::size(names) == settings_row_count && std::size(values) == settings_row_count);
        constexpr int visible = 6;
        const int first = std::max(0, selected - visible + 1);
        for (int i = first; i < first + visible; ++i) {
            const int y = 36 + (i - first) * 12;
            const bool enabled = i != 5 || timeout_index;
            if (i == selected) outline(row, {8, y, 232, y + 12}, highlight);
            text(row, 15, y + 2, names[i], enabled ? row.theme.text : row.theme.subdued);
            const int value_x = i == static_cast<int>(SettingsRow::unlock_destination) ? 118 : 142;
            text(row, value_x, y + 2, values[i], i == selected && enabled ? highlight : row.theme.muted);
        }
        row.fill(235, 36, 1, 72, row.theme.border);
        row.fill(235, 36 + (first * 72) / settings_row_count, 1,
                 visible * 72 / settings_row_count, highlight);
        const auto status = state.settings_status;
        const char *notice = status == SettingsStatus::failed ? "No se pudo guardar" :
                             status == SettingsStatus::saved ? "Ajustes guardados" :
                             status == SettingsStatus::dirty ? "Cambios sin guardar" :
                             selected == 5 && !timeout_index ? "Elige un tiempo de apagado" :
                             selected == static_cast<int>(SettingsRow::unlock_destination) ? "Izq / der: pantalla tras el PIN" :
                             selected == static_cast<int>(SettingsRow::app_order) ? "Izq / der: ordenar las apps" :
                             selected == 2 || selected == 3 || selected >= 7 ? "OK para abrir o restaurar" : "Izq / der: cambiar";
        description(row, 13, 108, notice, status == SettingsStatus::failed ? row.theme.danger : row.theme.muted);
        key_hint(row, 8, state.physical_keyboard ? "Fn+^v" : "^v", "Mover", highlight, row.theme.text, 122);
        key_hint(row, 83, state.physical_keyboard ? "Fn+2" : "F2", "Guardar", highlight, row.theme.text, 122);
    }
    key_hint(row, 175, state.physical_keyboard ? "Fn+`" : "ESC", "Volver", highlight, row.theme.text, 122);
}

void simulated_power_screen(const Row &row, const UiState &state) noexcept {
    launcher_header(row, state.menu_demo_status);
    text(row, 10, 21, "ENERGIA SIM", row.theme.text, 2);
    const auto mode = state.battery_saver_pending;
    char automatic[18]{}, idle[12]{}, sleep[12]{}, dim[10]{};
    const int threshold = battery_threshold(mode);
    if (threshold) std::snprintf(automatic, sizeof automatic, "Auto %d%%", threshold);
    std::snprintf(idle, sizeof idle, "%u s", static_cast<unsigned>(state.power_profile.idle_seconds));
    std::snprintf(sleep, sizeof sleep, "%u s", static_cast<unsigned>(state.power_profile.sleep_seconds));
    std::snprintf(dim, sizeof dim, "%u%%", static_cast<unsigned>(state.power_profile.idle_brightness));
    constexpr const char *names[] = {"Ahorro bateria", "Idle corto", "Idle largo", "Brillo idle"};
    const char *values[] = {threshold ? automatic : mode == BatterySaver::manual ? "Manual" : "Desactivado", idle, sleep, dim};
    for (int i = 0; i < 4; ++i) {
        const int y = 40 + i * 15;
        if (state.power_selection == i) outline(row, {8, y - 3, 232, y + 11}, row.highlight);
        text(row, 15, y, names[i], row.theme.text);
        text(row, 221 - static_cast<int>(std::strlen(values[i])) * 6, y, values[i], row.highlight);
    }
    const auto status = state.power_selection == 0 ? state.settings_status : state.power_status;
    const char *notice = status == SettingsStatus::failed ? "No se pudo guardar" :
        status == SettingsStatus::saved ? "Guardado" :
        status == SettingsStatus::dirty ? "Cambios sin guardar" : "F10: apagado SIM";
    description(row, 13, 105, notice, status == SettingsStatus::failed ? row.theme.danger : row.theme.muted);
    row.fill(8, 117, 224, 1, row.theme.text);
    key_hint(row, 8, "F2", "Guardar", row.highlight, row.theme.text, 122);
    key_hint(row, 160, "ESC", "Volver", row.highlight, row.theme.text, 122);
}

void quick_settings_screen(const Row &row, const UiState &state) noexcept {
    launcher_header(row, state.menu_demo_status && state.battery_percent >= 0);
    text(row,9,19,"Ajustes rapidos",row.theme.text);
    const bool failed=state.settings_status==SettingsStatus::failed;
    const bool dirty=state.settings_status==SettingsStatus::dirty;
    const bool saved=state.settings_status==SettingsStatus::saved;
    text(row,160,20,failed?"ERROR":dirty?"PENDIENTE":saved?"GUARDADO":"LISTO",failed?row.theme.danger:row.theme.muted);
    for(int i=0;i<3;++i) {
        const int y=32+i*26;
        const bool selected=i==state.settings_selection;
        row.fill(9,y+1,222,22,selected&&state.accent_index==0?row.theme.selected_app_card:row.theme.app_card);
        outline(row,{8,y,232,y+24},selected?row.highlight:row.theme.border);
        if(i==0) {
            text(row,13,y+3,"Brillo",row.theme.text);
            char brightness[12]{};
            const int percent=std::clamp(state.settings_brightness,10,100);
            std::snprintf(brightness,sizeof brightness,"< %d%% >",percent);
            text(row,225-static_cast<int>(std::strlen(brightness))*6,y+3,brightness,row.highlight);
            row.fill(13,y+15,104,4,row.theme.border);
            row.fill(13,y+15,104*percent/100,4,row.highlight);
            text(row,127,y+13,state.battery_saver_active&&percent>LockFlow::battery_saver_brightness?"Max. 35% ahorro":"Vista previa",row.theme.muted);
        } else if(i==1) {
            text(row,13,y+3,"Ahorro energia",row.theme.text);
            const auto mode=state.battery_saver_pending;
            const auto threshold=battery_threshold(mode);
            char automatic[18]{};
            if(threshold)std::snprintf(automatic,sizeof automatic,"< Auto %d%% >",threshold);
            const char *label=threshold?automatic:mode==BatterySaver::manual?"< Manual >":"< Desactivado >";
            text(row,225-static_cast<int>(std::strlen(label))*6,y+3,label,row.highlight);
            char battery[40]{};
            if(state.battery_percent<0)
                std::snprintf(battery,sizeof battery,"Actual: %s / Bateria N/D",state.battery_saver_active?"activo":"inactivo");
            else
                std::snprintf(battery,sizeof battery,"Actual: %s / Bateria %d%%",state.battery_saver_active?"activo":"inactivo",state.battery_percent);
            text(row,13,y+13,battery,row.theme.muted);
        } else {
            const bool available = state.audio_status != AudioStatus::unavailable;
            const bool failed_audio = state.audio_status == AudioStatus::failed;
            text(row,13,y+3,"Sonido",available ? row.theme.text : row.theme.muted);
            char volume[20]{};
            if (available && !failed_audio) {
                if (state.audio_volume == 0) std::snprintf(volume,sizeof volume,"< Silencio >");
                else std::snprintf(volume,sizeof volume,"< %d%% >",int(state.audio_volume));
                text(row,225-static_cast<int>(std::strlen(volume))*6,y+3,volume,row.highlight);
            } else text(row,207,y+3,"N/D",row.theme.muted);
            const char *hint = !available ? "Sin controlador" : failed_audio ? "Fallo / Reiniciar" :
                state.audio_volume == 0 ? "Prueba silenciada" : state.audio_status == AudioStatus::complete ?
                (state.menu_demo_status ? "Prueba simulada OK" : "Comando OK / Oir prueba") :
                (state.menu_demo_status ? "Enter: prueba simulada" : "Enter: tono breve");
            text(row,13,y+13,hint,failed_audio?row.theme.danger:row.theme.muted);
        }
    }
    row.fill(8,117,224,1,row.theme.text);
    key_hint(row,8,state.physical_keyboard?"Fn+2":"F2","Guardar",row.highlight,row.theme.text,122,3);
    description(row,99,124,"Flechas",row.theme.text);
    key_hint(row,161,state.physical_keyboard?"Fn+`":"ESC",dirty||failed?"Cancelar":"Volver",row.highlight,row.theme.text,122,3);
}

void battery_settings_screen(const Row &row, const UiState &state) noexcept {
    if (state.power_settings_available) {
        simulated_power_screen(row, state);
        return;
    }
    launcher_header(row, state.menu_demo_status);
    text(row, 10, 21, "BATERIA", row.theme.text, 2);
    if (state.standby_available) {
        const bool failed = state.settings_status == SettingsStatus::failed;
        const bool dirty = state.settings_status == SettingsStatus::dirty;
        const bool ready = !failed && !dirty;
        const auto selection = state.settings_selection;
        const auto role = [&](int index) { return selection == index ? row.highlight : row.theme.muted; };
        for(int i=0;i<3;++i) {
            const int y=39+i*21;
            outline(row,{8,y,232,y+19},selection==i?row.highlight:row.theme.border);
        }
        text(row,15,45,"Modo de ahorro",row.theme.text);
        const auto threshold=battery_threshold(state.battery_saver_pending);
        char automatic[18]{};
        if(threshold) std::snprintf(automatic,sizeof automatic,"Auto al %d%%",threshold);
        const char *label=threshold?automatic:state.battery_saver_pending==BatterySaver::manual?"Manual":"Desactivado";
        text(row,221-static_cast<int>(std::strlen(label))*6,45,label,role(0));
        text(row,15,66,"Apagar pantalla",row.theme.text);
        const auto index=static_cast<unsigned>(state.display_timeout);
        const char *limit=index<static_cast<unsigned>(display_timeout_count)?display_timeout_labels[index]:"N/D";
        text(row,221-static_cast<int>(std::strlen(limit))*6,66,limit,role(1));
        text(row,15,87,"Reposo seguro",ready?row.theme.text:row.theme.muted);
        text(row,221-2*6,87,"OK",ready?role(2):row.theme.muted);
        char battery[32]{};
        if(state.menu_demo_status && state.battery_percent<0) std::snprintf(battery,sizeof battery,"Bateria SIM / sin lectura");
        else if(state.battery_percent>=0 && state.battery_percent<=100)
            std::snprintf(battery,sizeof battery,"Bateria: %d%%",state.battery_percent);
        else std::snprintf(battery,sizeof battery,"Bateria: N/D");
        const char *message=failed?"Error: guardar primero":dirty?"Guarda cambios primero":
            selection==2?"Bloqueo y pantalla apagada":state.battery_saver_active?"Ahorro activo: max. 30 s":battery;
        description(row,13,105,message,failed?row.theme.danger:row.theme.muted);
        row.fill(8,117,224,1,row.theme.text);
        key_hint(row, 8, state.physical_keyboard ? "Fn+2" : "F2", "Guardar", row.highlight, row.theme.text, 122, 2);
        description(row, 99, 124, "Flechas", row.theme.text);
        key_hint(row, 160, state.physical_keyboard ? "Fn+`" : "ESC", "Volver", row.highlight, row.theme.text, 122, 2);
        return;
    }
    outline(row, {8, 41, 232, 60}, row.highlight);
    text(row, 15, 47, "Modo de ahorro", row.theme.text);
    const auto mode = state.battery_saver_pending;
    const int threshold = battery_threshold(mode);
    char automatic[18]{};
    if (threshold) std::snprintf(automatic, sizeof automatic, "Auto al %d%%", threshold);
    const char *label = threshold ? automatic : mode == BatterySaver::manual ? "Manual" : "Desactivado";
    text(row, 221 - static_cast<int>(std::strlen(label)) * 6, 47, label, row.highlight);
    if (threshold && state.battery_percent < 0)
        text(row, 15, 66, "Nivel de bateria no disponible", row.theme.muted);
    const bool enabled = mode != BatterySaver::off;
    text(row, 15, 80, "Brillo max. con ahorro", row.theme.muted);
    text(row, enabled ? 199 : 170, 80, enabled ? "35%" : "Normal", row.theme.text);
    text(row, 15, 93, "Apagar pantalla", row.theme.muted);
    text(row, enabled ? 193 : 170, 93, enabled ? "30 s" : "Normal", row.theme.text);
    const bool failed = state.settings_status == SettingsStatus::failed;
    const char *notice = failed ? "No se pudo guardar" : state.settings_status == SettingsStatus::saved
        ? "Ajustes guardados" : state.settings_status == SettingsStatus::dirty
        ? "Cambios sin guardar" : "OK para cambiar";
    description(row, 13, 108, notice, failed ? row.theme.danger : row.theme.muted);
    row.fill(8, 117, 224, 1, row.theme.text);
    key_hint(row, 8, state.physical_keyboard ? "Fn+2" : "F2", "Guardar", row.highlight, row.theme.text, 122);
    key_hint(row, 160, state.physical_keyboard ? "Fn+`" : "ESC", "Volver", row.highlight, row.theme.text, 122);
}

void keyboard_test_screen(const Row &row, const UiState &state) noexcept {
    launcher_header(row, state.menu_demo_status);
    text(row, 10, 21, "Prueba de teclas", row.theme.text, 2);
    text(row, 120, 45, "Pulsa una tecla o un atajo", row.theme.muted, 1, true);
    const auto *label = state.test_key_count && state.last_test_key ? state.last_test_key : "--";
    text(row, 120, 63, label, row.highlight, 2, true);
    char count[24]{};
    std::snprintf(count, sizeof count, "Pulsaciones: %u", state.test_key_count);
    text(row, 120, 91, count, row.theme.muted, 1, true);
    apps_footer(row, state, nullptr, nullptr);
}

void terminal_settings_screen(const Row &row, const UiState &state) noexcept {
    launcher_header(row, state.menu_demo_status);
    text(row, 10, 21, "Terminal", row.theme.text, 2);
    row.fill(8, 117, 224, 1, row.theme.text);
    const auto back = state.physical_keyboard ? "Fn+`" : "ESC";
    if (state.history_notice == HistoryNotice::confirm) {
        text(row, 120, 55, "Borrar historial guardado?", row.theme.text, 1, true);
        text(row, 120, 75, "No borra archivos ni ajustes.", row.theme.muted, 1, true);
        key_hint(row, 8, "OK", "Borrar", row.highlight, row.theme.text, 122);
        key_hint(row, 149, back, "Cancelar", row.highlight, row.theme.text, 122);
        return;
    }
    const char *names[] = {"Carpeta inicial", "Guardar historial", "Letra", "Borrar guardado"};
    const char *starts[] = {"< Inicio >", "< microSD >", "< Ultima >"};
    const int idx = std::clamp(static_cast<int>(state.terminal_start), 0, 2);
    const char *values[] = {starts[idx], !state.history_store_available ? "No disponible" :
                            state.keep_history ? "< Si >" : "< No >",
                            state.reading_font == ReadingFont::large ? "< Grande >" : "< Compacta >",
                            state.history_store_available ? "OK" : "--"};
    for (int i = 0; i < 4; ++i) {
        const int y = 39 + i * 16;
        if (state.terminal_settings_selection == i) outline(row, {8, y, 232, y + 15}, row.highlight);
        text(row, 14, y + 4, names[i], row.theme.text);
        if (i == 2) reading_text(row, 143, y + 3, values[i], row.theme.muted, state.reading_font);
        else text(row, 143, y + 4, values[i], row.theme.muted);
    }
    const auto notice = state.history_notice;
    const auto status = state.settings_status;
    const char *message = notice == HistoryNotice::erased ? "Historial borrado" :
                          notice == HistoryNotice::error ? "No se pudo borrar" :
                          status == SettingsStatus::failed ? "No se pudo guardar" :
                          status == SettingsStatus::saved ? "Ajustes guardados" :
                          status == SettingsStatus::dirty ? "Cambios sin guardar" :
                          notice == HistoryNotice::load_error ? "No se pudo leer el historial" :
                          state.terminal_settings_selection == 0 ? "Ultima: solo en esta sesion" :
                          state.terminal_settings_selection == 1 ? "Solo comandos sin argumentos" :
                          state.terminal_settings_selection == 3 ? "OK para borrar" : "Terminal y visor de archivos";
    const bool failed = notice == HistoryNotice::error || notice == HistoryNotice::load_error ||
                        status == SettingsStatus::failed;
    description(row, 13, 106, message, failed ? row.theme.danger : row.theme.muted);
    key_hint(row, 8, state.physical_keyboard ? "Fn+^v" : "^v", "Mover", row.highlight, row.theme.text, 122);
    key_hint(row, 83, state.physical_keyboard ? "Fn+2" : "F2", "Guardar", row.highlight, row.theme.text, 122);
    key_hint(row, 175, back, "Volver", row.highlight, row.theme.text, 122);
}

void security_screen(const Row &row, const UiState &state, bool changing) noexcept {
    launcher_header(row, state.menu_demo_status);
    text(row, 10, 21, changing ? "Cambiar clave" : "Seguridad", row.theme.text, 2);
    row.fill(8, 117, 224, 1, row.theme.text);
    const auto back = state.physical_keyboard ? "Fn+`" : "ESC";
    const auto notice = state.security_notice;
    if (changing) {
        const auto stage = state.key_change_stage;
        text(row, 15, 44, stage == KeyChangeStage::current ? "Clave actual" :
             stage == KeyChangeStage::replacement ? "Nueva clave" : "Repite la nueva clave", row.theme.text);
        outline(row, {12, 57, 228, 74}, row.highlight);
        for (int i = 0, n = std::clamp(state.key_change_length, 0, static_cast<int>(LockInput::capacity)); i < n; ++i)
            row.fill(18 + i * 7, 64, 3, 3, row.highlight);
        const char *message = notice == SecurityNotice::denied ? "Clave incorrecta o espera activa" :
             notice == SecurityNotice::io ? "No se pudo guardar la clave" :
             notice == SecurityNotice::mismatch ? "Las claves no coinciden" :
             notice == SecurityNotice::too_long ? "Clave demasiado larga. Reintenta" :
             notice == SecurityNotice::weak || stage == KeyChangeStage::replacement ? "12-19: letras y numero o signo" :
             "La clave no se muestra";
        description(row, 13, 87, message, notice == SecurityNotice::none ? row.theme.muted : row.theme.danger);
        key_hint(row, 8, "OK", "Continuar", row.highlight, row.theme.text, 122);
        key_hint(row, 147, back, "Cancelar", row.highlight, row.theme.text, 122);
        return;
    }
    const char *labels[] = {"< Nunca >", "< 1 min >", "< 5 min >", "< 15 min >"};
    const auto selected = std::clamp(state.security_selection, 0, 2);
    const auto timeout = std::clamp(static_cast<int>(state.auto_lock), 0, 3);
    const char *names[] = {"Bloqueo automático", "Cambiar clave", "Bloqueo rápido"};
    const char *values[] = {labels[timeout], state.can_change_key ? ">" : "No disponible",
                            state.quick_lock ? "< Sí >" : "< No >"};
    for (int i = 0; i < 3; ++i) {
        const int y = 41 + i * 16;
        if (i == selected) outline(row, {8, y, 232, y + 15}, row.highlight);
        text(row, 14, y + 4, names[i], row.theme.text);
        text(row, 145, y + 4, values[i], i == selected ? row.highlight : row.theme.muted);
    }
    const auto status = state.settings_status;
    const char *message = notice == SecurityNotice::saved ? "Clave actualizada" :
         status == SettingsStatus::failed ? "No se pudo guardar" :
         status == SettingsStatus::saved ? "Ajustes guardados" :
         status == SettingsStatus::dirty ? "Cambios sin guardar" : "Independiente de apagar pantalla";
    if (selected == 2) description(row, 13, 93,
        state.physical_keyboard ? "Atajo: Fn+9" : "Atajo: F9", row.theme.text);
    description(row, 13, 105, message, status == SettingsStatus::failed ? row.theme.danger : row.theme.muted);
    key_hint(row, 8, state.physical_keyboard ? "Fn+^v" : "^v", "Mover", row.highlight, row.theme.text, 122);
    key_hint(row, 83, state.physical_keyboard ? "Fn+2" : "F2", "Guardar", row.highlight, row.theme.text, 122);
    key_hint(row, 175, back, "Volver", row.highlight, row.theme.text, 122);
}

} // namespace basalt::render_detail
