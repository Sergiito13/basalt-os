#include "render_internal.hpp"

#include <cstdio>
#include <cstring>
#include <iterator>

namespace basalt::render_detail {

void app_icon(const Row &row, AppId id, int x, int y) noexcept {
    constexpr Color colors[] {rgb(89, 180, 246), rgb(107, 218, 173), rgb(194, 155, 250),
                             rgb(247, 151, 92), rgb(105, 206, 219), rgb(113, 199, 255)};
    const auto ink = colors[static_cast<unsigned>(id)];
    row.fill(x, y, 24, 24, rgb(19, 25, 34));
    outline(row, {x, y, x + 24, y + 24}, ink);
    switch (id) {
    case AppId::subnet:
        row.fill(x + 10, y + 5, 4, 4, ink);
        row.line(x + 11, y + 9, x + 11, y + 12, row.theme.text);
        row.line(x + 6, y + 12, x + 17, y + 12, row.theme.text);
        for (const int dx : {6, 11, 17}) {
            row.line(x + dx, y + 12, x + dx, y + 15, row.theme.text);
            row.fill(x + dx - 1, y + 15, 3, 3, ink);
        }
        break;
    case AppId::calculator:
        row.box(x + 6, y + 5, 12, 14, ink);
        row.fill(x + 8, y + 8, 8, 2, ink);
        for (int dy : {12, 15}) for (int dx : {8, 11, 14})
            row.fill(x + dx, y + dy, 2, 1, row.theme.text);
        break;
    case AppId::stopwatch:
        row.box(x + 6, y + 7, 12, 12, ink);
        row.fill(x + 10, y + 4, 4, 2, ink);
        row.line(x + 12, y + 9, x + 12, y + 13, row.theme.text);
        row.line(x + 12, y + 13, x + 15, y + 15, row.theme.text);
        break;
    case AppId::converter:
        row.line(x + 5, y + 9, x + 18, y + 9, ink);
        row.line(x + 15, y + 6, x + 18, y + 9, row.theme.text);
        row.line(x + 18, y + 9, x + 15, y + 12, row.theme.text);
        row.line(x + 5, y + 15, x + 18, y + 15, ink);
        row.line(x + 8, y + 12, x + 5, y + 15, row.theme.text);
        row.line(x + 5, y + 15, x + 8, y + 18, row.theme.text);
        break;
    case AppId::monitor:
        row.fill(x + 6, y + 13, 3, 5, ink);
        row.fill(x + 10, y + 9, 3, 9, ink);
        row.fill(x + 14, y + 5, 3, 13, ink);
        row.fill(x + 4, y + 19, 16, 1, row.theme.text);
        break;
    case AppId::network:
        row.line(x + 5, y + 10, x + 9, y + 6, ink);
        row.line(x + 9, y + 6, x + 14, y + 6, ink);
        row.line(x + 14, y + 6, x + 18, y + 10, ink);
        row.line(x + 8, y + 13, x + 11, y + 10, ink);
        row.line(x + 11, y + 10, x + 15, y + 13, ink);
        row.fill(x + 11, y + 15, 2, 2, row.theme.text);
        break;
    }
}


namespace {
const char *supervisor_label(SupervisorState state) noexcept {
    switch (state) {
    case SupervisorState::idle: return "Apps instaladas";
    case SupervisorState::active: return "App activa";
    case SupervisorState::paused: return "App pausada";
    case SupervisorState::cancellation_requested: return "Cancelacion solicitada";
    case SupervisorState::finished: return "App finalizada";
    case SupervisorState::failed: return "App fallo";
    }
    return "Apps instaladas";
}
}

void global_search_screen(const Row &row, const UiState &state) noexcept {
    launcher_header(row, state.menu_demo_status);
    if (!state.global_search) return;
    const auto &s=*state.global_search;
    text(row, 9, 19, s.details() ? "Ayuda de comando" : "Buscador global", row.theme.text);
    char count[16]{};
    std::snprintf(count,sizeof count,"%d/%d",s.count()?s.selection()+1:0,s.count());
    text(row, 198, 19, count,row.theme.muted);
    if (s.details()) {
        const auto h=s.hit(s.selection());
        text(row, 12, 38, h.name,row.highlight,2);
        text(row, 12, 58, h.alternate,row.theme.text);
        description(row, 12, 72,h.summary,row.theme.text);
        description(row, 12, 85,h.arguments,row.theme.muted);
        text(row, 12, 102,"Solo ayuda; no se ejecuta",row.theme.muted);
        apps_footer(row,state,nullptr,nullptr);
        return;
    }
    row.box(8,30,224,16,row.highlight);
    text(row,12,35,*s.query()?s.query():"Escribe para buscar", *s.query()?row.theme.text:row.theme.muted);
    if(*s.query()) row.fill(12+static_cast<int>(std::strlen(s.query()))*6,35,1,7,row.highlight);
    if(!s.count()) text(row,120,75,"Sin resultados",row.theme.muted,1,true);
    for(int slot=0;slot<GlobalSearch::visible_rows;++slot) {
        const int index=s.first()+slot;
        if(index>=s.count()) break;
        const auto h=s.hit(index);
        const int y=50+slot*21;
        const bool selected=index==s.selection();
        row.fill(9,y+1,222,18,selected&&state.accent_index==0?row.theme.selected_app_card:row.theme.app_card);
        outline(row,{8,y,232,y+20},selected?row.highlight:row.theme.border);
        text(row,13,y+3,h.name,row.theme.text);
        const char* type=(h.kind==SearchKind::app||h.kind==SearchKind::wifi)?"APP":h.kind==SearchKind::setting?"AJUSTE":(h.kind==SearchKind::launcher||h.kind==SearchKind::notifications||h.kind==SearchKind::quick_settings)?"MENU":"AYUDA";
        description(row,13,y+12,h.summary,row.theme.muted);
        description(row,199,y+4,type,row.highlight);
    }
    apps_footer(row,state,"Abrir",nullptr);
    description(row,102,124,"Flechas",row.theme.text);
}

namespace {
struct NoticeCopy { const char *title, *source, *line1, *line2, *line3; };
NoticeCopy notice_copy(EventCode code) noexcept {
    switch (code) {
    case EventCode::sd_unavailable: return {"microSD no lista", "Almacenamiento", "La tarjeta no esta", "disponible.", "Comprueba su conexion."};
    case EventCode::degraded_sd: return {"microSD no disponible", "Almacenamiento", "Modo degradado por SD.", "Documentos restringidos.", "Comprueba la tarjeta."};
    case EventCode::sd_failed: return {"Fallo microSD", "Almacenamiento", "No se pudo acceder", "a los metadatos.", "Consulta el Monitor."};
    case EventCode::sd_ready: case EventCode::recovered_sd: return {"microSD disponible", "Almacenamiento", "Se ha observado acceso", "a la tarjeta.", ""};
    case EventCode::saver_enabled: return {"Ahorro activo", "Bateria", "El ahorro de energia", "se ha activado.", ""};
    case EventCode::saver_disabled: return {"Ahorro inactivo", "Bateria", "El ahorro de energia", "se ha desactivado.", ""};
    case EventCode::app_finished: return {"Tarea finalizada", "Sistema", "Se ha cerrado la app.", "No hay datos privados.", ""};
    case EventCode::app_failed: return {"Fallo de app", "Sistema", "No pudo completar", "su ciclo de vida.", "Consulta el Monitor."};
    case EventCode::app_step_overrun: return {"App lenta", "Sistema", "Paso de app >50 ms.", "Consulta el Monitor.", ""};
    case EventCode::degraded_ram: return {"RAM restringida", "Sistema", "Margen de memoria bajo.", "Funciones restringidas.", ""};
    case EventCode::recovered_ram: return {"RAM recuperada", "Sistema", "Margen de memoria", "recuperado.", ""};
    case EventCode::degraded_wifi: return {"Red degradada", "Red", "Fallo de proveedor.", "Consulta diagnostico.", ""};
    case EventCode::recovered_wifi: return {"Red recuperada", "Red", "Proveedor recuperado.", "No implica Internet.", ""};
    case EventCode::settings_saved: return {"Ajustes guardados", "Sistema", "Cambios de ajustes", "guardados correctamente.", ""};
    case EventCode::sessions_busy: return {"Cierra tarea", "Sistema", "Una tarea impide", "cambiar de sesion.", ""};
    default: return {describe(code).text, "Sistema", "Aviso observado.", "", ""};
    }
}
void notice_time(char *out, std::size_t size, const NoticeCopy &copy, SystemEvent event) noexcept {
    std::snprintf(out,size,"%s / +%lus",copy.source,static_cast<unsigned long>(event.seconds));
}
}

void notification_screen(const Row &row, const UiState &state) noexcept {
    launcher_header(row, state.menu_demo_status);
    const auto *c = state.notifications;
    const bool details = c && c->details(), confirm = c && c->confirming();
    text(row,9,19,details ? "Detalle del aviso" : confirm ? "Vaciar avisos" : "Notificaciones",row.theme.text);
    text(row,170,19,state.menu_demo_status ? "SIM" : "OBS",row.theme.muted);
    char count[16]{};
    if (!details && !confirm) {
        std::snprintf(count,sizeof count,"%d/%d",c && c->count()?c->selection()+1:0,c?c->count():0);
        text(row,198,19,count,row.theme.muted);
    }
    if (confirm) {
        row.fill(9,33,222,68,row.theme.app_card);
        outline(row,{8,32,232,102},row.highlight);
        text(row,13,39,"Descartar todos los avisos?",row.theme.text);
        text(row,13,56,"Se conserva el diario",row.theme.muted);
        text(row,13,67,"de diagnostico.",row.theme.muted);
        text(row,13,86,"OK confirma / ESC cancela",row.theme.text);
        apps_footer(row,state,"Confirmar",nullptr);
        return;
    }
    if (!c || !c->available()) {
        text(row,120,59,"Fuente no disponible",row.theme.muted,1,true);
        text(row,120,76,"No se inventan avisos",row.theme.muted,1,true);
        apps_footer(row,state,nullptr,nullptr); return;
    }
    if (details) {
        const auto event=c->at(c->selection());
        if (!event) return;
        const auto copy=notice_copy(event->code);
        char sub[40]{}; notice_time(sub,sizeof sub,copy,*event);
        row.fill(9,33,222,68,row.theme.app_card);
        outline(row,{8,32,232,102},row.highlight);
        text(row,13,37,copy.title,row.highlight);
        text(row,13,50,sub,row.theme.muted);
        text(row,13,64,copy.line1,row.theme.text);
        text(row,13,76,copy.line2,row.theme.text);
        text(row,13,89,copy.line3,row.theme.text);
        apps_footer(row,state,nullptr,"Borrar");
        text(row,11,123,"Leido",row.theme.muted);
        return;
    }
    if (!c->count()) text(row,120,75,"Sin avisos de sesion",row.theme.muted,1,true);
    for (int slot=0;slot<NotificationCenter::rows;++slot) {
        const int index=c->first()+slot;
        const auto event=c->at(index);
        if (!event) break;
        const int y=32+slot*26;
        const bool selected=index==c->selection();
        const auto copy=notice_copy(event->code);
        char sub[40]{};notice_time(sub,sizeof sub,copy,*event);
        row.fill(9,y+1,222,22,selected&&state.accent_index==0?row.theme.selected_app_card:row.theme.app_card);
        outline(row,{8,y,232,y+24},selected?row.highlight:row.theme.border);
        text(row,13,y+3,copy.title,row.theme.text);
        text(row,13,y+13,sub,row.theme.muted);
        const auto level=describe(event->code).level;
        const auto ink=level==EventLevel::error?row.theme.danger:row.highlight;
        text(row,192,y+3,c->new_at(index)?"NUEVO":level==EventLevel::error?"FALLO":level==EventLevel::warning?"AVISO":"LEIDO",ink);
    }
    row.fill(8,117,224,1,row.theme.text);
    if(c->count()) {
        key_hint(row,4,"OK","Abrir",row.highlight,row.theme.text,122,3);
        key_hint(row,51,state.physical_keyboard?"Fn+2":"F2","Vaciar",row.highlight,row.theme.text,122,3);
        description(row,112,124,"Flechas",row.theme.text);
    }
    key_hint(row,179,state.physical_keyboard?"Fn+`":"ESC","Volver",row.highlight,row.theme.text,122,3);
}

void apps_screen(const Row &row, const UiState &state) noexcept {
    const auto highlight = row.highlight;
    launcher_header(row, state.menu_demo_status);
    static constexpr Apps fallback{};
    const auto &apps = state.apps ? *state.apps : fallback;
    const char *requirement = requirement_note(state.app_requirement);
    text(row, 9, 19, apps.favorite_save_failed() ? "No se pudo guardar" : requirement ? requirement :
        state.supervisor ? supervisor_label(state.supervisor->supervision()) : "Apps instaladas",
        apps.favorite_save_failed() || !state.app_requirement.allowed ? row.theme.danger : row.theme.text);
    char count[32]{};
    std::snprintf(count, sizeof count, "%d/%d", apps.selection() + 1, Apps::count);
    text(row, 207, 19, count, row.theme.muted);
    for (int slot = 0; slot < Apps::columns * Apps::visible_rows; ++slot) {
        const int index = apps.first_row() * Apps::columns + slot;
        if (index >= Apps::count) break;
        const int x = 8 + (slot % Apps::columns) * 112;
        const int y = 33 + (slot / Apps::columns) * 40;
        const bool selected = index == apps.selection();
        const auto &app = apps.at(index);
        row.fill(x + 1, y + 1, 104, 35, selected && state.accent_index == 0 ? row.theme.selected_app_card : row.theme.app_card);
        outline(row, {x, y, x + 107, y + 37}, selected ? highlight : row.theme.border);
        app_icon(row, app.id, x + 6, y + 6);
        text(row, x + 34, y + 8, app.name, row.theme.text);
        description(row, x + 34, y + 22, app.category, row.theme.muted);
        if (apps.favorite(app.id)) text(row, x + 95, y + 22, "*", highlight);
    }
    if (Apps::rows > Apps::visible_rows) {
        constexpr int track = 77;
        constexpr int thumb = track * Apps::visible_rows / Apps::rows;
        row.fill(232, 33, 2, track, row.theme.border);
        row.fill(232, 33 + (track - thumb) * apps.first_row() / (Apps::rows - Apps::visible_rows),
                 2, thumb, highlight);
    }
    apps_footer(row, state, "Abrir", apps.favorite(apps.selected()) ? "Desmarcar" : "Favorito");
}

void format_ipv4(char (&out)[16], std::uint32_t address) noexcept {
    std::snprintf(out, sizeof out, "%u.%u.%u.%u",
                  static_cast<unsigned>((address >> 24) & 255), static_cast<unsigned>((address >> 16) & 255),
                  static_cast<unsigned>((address >> 8) & 255), static_cast<unsigned>(address & 255));
}

void subnet_screen(const Row &row, const UiState &state, const Apps &apps) noexcept {
    text(row, 200, 30, "IPv4", row.theme.muted);
    row.box(10, 48, 220, 14, row.highlight);
    const auto *input = apps.input();
    if (*input) text(row, 15, 52, input, row.theme.text);
    else text(row, 21, 52, "IP/prefijo", row.theme.muted);
    row.fill(15 + static_cast<int>(std::strlen(input)) * 6, 52, 1, 7, row.highlight);

    if (apps.result_error()) {
        text(row, 120, 83, "IP/prefijo no vÃ¡lido", row.theme.danger, 1, true);
        description(row, 15, 67, "Ej: 192.168.10.37/27", row.theme.muted);
    } else if (const auto &subnet = apps.subnet()) {
        char mask[16], network[16], broadcast[16], first[16], last[16], range[34], hosts[32];
        format_ipv4(mask, subnet->mask);
        format_ipv4(network, subnet->network);
        format_ipv4(broadcast, subnet->broadcast);
        format_ipv4(first, subnet->first);
        format_ipv4(last, subnet->last);
        if (subnet->first == subnet->last) std::snprintf(range, sizeof range, "%s", first);
        else std::snprintf(range, sizeof range, "%s - %s", first, last);
        if (subnet->prefix == 31) std::snprintf(hosts, sizeof hosts, "2 endpoints (P2P)");
        else if (subnet->prefix == 32) std::snprintf(hosts, sizeof hosts, "1 IP");
        else std::snprintf(hosts, sizeof hosts, "%llu IPs Ãºtiles", static_cast<unsigned long long>(subnet->address_count));

        text(row, 12, 66, "MÃ¡scara", row.theme.muted);
        text(row, 12, 75, "Red", row.theme.muted);
        text(row, 12, 84, "Broadcast", row.theme.muted);
        text(row, 12, 93, "Rango", row.theme.muted);
        text(row, 12, 102, "Hosts", row.theme.muted);
        text(row, 72, 66, mask, row.theme.text);
        text(row, 72, 75, network, row.theme.text);
        text(row, 72, 84, subnet->has_broadcast() ? broadcast : "No aplica", row.theme.text);
        if (std::strlen(range) <= 29) text(row, 62, 93, range, row.theme.text);
        else description(row, 72, 94, range, row.theme.text);
        text(row, 72, 102, hosts, row.highlight);
    } else {
        description(row, 15, 67, "Ej: 192.168.10.37/27", row.theme.muted);
        text(row, 120, 94, "Pulsa OK para calcular", row.theme.text, 1, true);
    }
    apps_footer(row, state, "Calcular", "Limpiar");
}

void app_tool_screen(const Row &row, const UiState &state) noexcept {
    launcher_header(row, state.menu_demo_status);
    if (!state.apps) return;
    const auto &apps = *state.apps;
    const auto &app = apps.at(apps.selection());
    app_icon(row, app.id, 12, 22);
    text(row, 44, 27, app.name, row.theme.text, 2);
    if (state.supervisor) text(row, 44, 18, state.supervisor->over_budget() ? "Paso >50ms" :
        supervisor_label(state.supervisor->supervision()), state.supervisor->over_budget() ? row.theme.danger : row.theme.muted);
    if (app.id == AppId::subnet) {
        subnet_screen(row, state, apps);
        return;
    }
    if (app.id == AppId::stopwatch) {
        const auto seconds = apps.seconds();
        char clock[24]{};
        std::snprintf(clock, sizeof clock, "%02llu:%02u:%02u", static_cast<unsigned long long>(seconds / 3600),
                      static_cast<unsigned>(seconds / 60 % 60), static_cast<unsigned>(seconds % 60));
        text(row, 120, app_clock_layout::top, clock, row.theme.text, 2, true);
        text(row, 120, 84, !state.app_clock ? "Reloj no disponible" : apps.running() ? "En marcha" : "En pausa",
             row.theme.muted, 1, true);
        apps_footer(row, state, state.app_clock ? (apps.running() ? "Pausar" : "Iniciar") : nullptr,
                    state.app_clock && !apps.running() ? "Cero" : nullptr);
    } else {
        const bool convert = app.id == AppId::converter;
        text(row, 12, 52, convert ? (apps.to_fahrenheit() ? "Celsius a Fahrenheit" : "Fahrenheit a Celsius")
                                  : "Operacion con enteros", row.theme.muted);
        row.box(10, 64, 220, 18, row.theme.border);
        text(row, 15, 70, apps.input()[0] ? apps.input() : "Escribe aqui", apps.input()[0] ? row.theme.text : row.theme.muted);
        text(row, 15, 94, apps.result()[0] ? apps.result() : "-", apps.result_error() ? row.theme.danger : row.highlight);
        apps_footer(row, state, convert ? "Convertir" : "Calcular", convert ? "Cambiar" : "Limpiar");
    }
}

static void wifi_connection_screen(const Row &row, const UiState &state, const WifiInspector &wifi) noexcept {
    using Link = WifiInspector::Link;
    text(row, 8, 17, "Gestor Wi-Fi", row.theme.text, 2);
    text(row, 190, 20, state.menu_demo_status ? "DEMO" : "2.4 GHz", row.theme.muted);
    char name[33]{};
    std::snprintf(name, sizeof name, "%.32s", wifi.target().name.data());
    row.fill(9, 34, 222, 29, row.theme.app_card);
    outline(row, {8, 33, 232, 64}, row.theme.border);
    text(row, 14, 38, name[0] ? name : "SSID manual", row.theme.text);
    char security[36]{};
    std::snprintf(security, sizeof security, "%s / Red autorizada", wifi_auth_label(wifi.target().auth));
    text(row, 14, 51, security, row.theme.muted);
    const char *action = wifi_requires_password(wifi.target().auth) ? "Nueva clave" : "Reconectar";
    const char *message = nullptr;
    switch (wifi.link()) {
    case Link::ssid:
        text(row, 8, 70, "Escribe el SSID exacto", row.theme.text);
        outline(row, {8, 79, 232, 97}, row.highlight);
        text(row, 14, 85, name[0] ? name : "Nombre (1-32 ASCII)", row.theme.text);
        text(row, 8, 106, "Sin barrido adicional", row.theme.muted);
        action = name[0] ? "Siguiente" : nullptr;
        break;
    case Link::auth:
        text(row, 8, 73, "Tipo de seguridad", row.theme.muted);
        outline(row, {8, 82, 232, 100}, row.highlight);
        text(row, 14, 88, "<", row.highlight);
        text(row, 120, 88, wifi_auth_label(wifi.target().auth), row.theme.text, 1, true);
        text(row, 220, 88, ">", row.highlight);
        text(row, 8, 106, "Flechas: elegir / OK sigue", row.theme.muted);
        action = "Siguiente";
        break;
    case Link::confirm:
        if (wifi.target().auth == WifiAuth::open) {
            text(row, 8, 72, "RED ABIERTA: sin cifrado", row.theme.danger);
            text(row, 8, 86, "No envies datos sensibles", row.theme.text);
        } else {
            text(row, 8, 72, "OWE: cifrada sin clave", row.highlight);
            text(row, 8, 86, "No identifica al router", row.theme.text);
        }
        text(row, 8, 106, "OK autoriza la conexion", row.theme.muted);
        action = "Conectar";
        break;
    case Link::password: {
        text(row, 8, 70, "Clave temporal (8-63)", row.theme.muted);
        char length[10]{};
        std::snprintf(length, sizeof length, "%u/63", static_cast<unsigned>(wifi.password_size()));
        text(row, 190, 70, length, row.theme.muted);
        outline(row, {8, 79, 232, 97}, row.highlight);
        // Never put the input in a render buffer, not even briefly.
        char mask[30]{};
        const auto count = wifi.password_size();
        std::fill_n(mask, std::min<std::size_t>(count, sizeof mask - 1), '*');
        text(row, 14, 85, count ? mask : "Escribe la clave", row.theme.text);
        text(row, 8, 106, state.menu_demo_status ? "Demo: clave de ejemplo" : "No se guarda / OK autoriza", row.theme.muted);
        action = count >= 8 ? "Conectar" : nullptr;
        break;
    }
    case Link::connecting: message = "Conectando / DHCP..."; action = nullptr; break;
    case Link::connected: {
        char address[24]{};
        const auto &ip = wifi.ip();
        std::snprintf(address, sizeof address, "%u.%u.%u.%u", unsigned(ip[0]), unsigned(ip[1]), unsigned(ip[2]), unsigned(ip[3]));
        text(row, 8, 72, "IP asignada", row.highlight);
        text(row, 8, 86, "IPv4", row.theme.muted);
        text(row, 52, 86, address, row.theme.text);
        text(row, 8, 106, "Se corta al salir o bloquear", row.theme.muted);
        action = "Desconectar";
        break;
    }
    case Link::error: message = "Error de conexion"; break;
    case Link::lost: message = "Conexion perdida"; break;
    case Link::timeout: message = "Tiempo agotado (20 s)"; break;
    case Link::cancelled: message = "Cancelado"; break;
    case Link::disconnected: message = "Desconectado"; break;
    case Link::cleanup_error: message = "Reinicio Wi-Fi requerido"; action = nullptr; break;
    }
    if (message) text(row, 8, 82, message, row.theme.text);
    if (action) key_hint(row, 10, "OK", action, row.highlight, row.theme.text, 122, 6);
}

void ble_screen(const Row &row, const UiState &state) noexcept {
    const auto *ble = state.ble;
    launcher_header(row, ble && ble->simulated());
    text(row, 8, 17, "Bluetooth BLE", row.theme.text, 2);
    if (!ble) return;
    text(row, 182, 20, ble->simulated() ? "SIMULADO" : "PASIVO", row.highlight);
    using Status = BleInspector::Status;
    const auto status = ble->status();
    const auto &scan = ble->scan();
    const char *back = state.physical_keyboard ? "Fn+`" : "ESC";
    const char *details = state.physical_keyboard ? "Fn+1" : "F1";
    row.fill(8, 117, 224, 1, row.theme.text);
    key_hint(row, 165, back, status == Status::scanning ? "Cancelar" : "Volver", row.highlight, row.theme.text, 122, 6);
    if (ble->detail_open()) {
        const auto &entry = scan.reports[ble->selected()];
        char title[40]{}, rssi[18]{}, counter[20]{};
        std::snprintf(title, sizeof title, "%.24s", entry.name[0] ? entry.name.data() : "(Sin nombre)");
        std::snprintf(rssi, sizeof rssi, "%d dBm", entry.rssi);
        text(row, 8, 34, title, row.theme.text);
        text(row, 180, 34, entry.rssi == 127 ? "RSSI N/D" : rssi, row.highlight);
        text(row, 8, 51, "UUID anunciado (no GATT)", row.theme.muted);
        if (!entry.uuid_count)
            text(row, 120, 70, "No anunciado", row.theme.text, 1, true);
        else {
            const auto &uuid = entry.uuids[ble->uuid_index()];
            char first[23]{};
            std::snprintf(first, sizeof first, "%.22s", uuid.data());
            text(row, 8, 67, first, row.theme.text);
            if (uuid[22]) text(row, 8, 80, uuid.data() + 22, row.theme.text);
            std::snprintf(counter, sizeof counter, "%d/%d%s", ble->uuid_index() + 1,
                          entry.uuid_count, entry.more_uuids ? "+" : "");
            text(row, 8, 101, counter, row.highlight);
            if (entry.uuid_count > 1) text(row, 50, 101, "Flechas: UUID", row.theme.muted);
        }
        return;
    }
    const char *status_text = status == Status::idle ? "OK: escaneo pasivo 5 s" :
        status == Status::scanning ? "Escaneando sin transmitir..." :
        status == Status::cancelled ? "Escaneo cancelado" :
        status == Status::error ? "Error de escaneo" :
        status == Status::fault ? "Reinicio requerido" :
        status == Status::busy ? "Radio ocupada / sin memoria" : "Sin anuncios visibles";
    if (status != Status::ready || !scan.count) {
        text(row, 120, 65, status_text, row.theme.text, 1, true);
        text(row, 120, 87, "Sin conectar ni emparejar", row.theme.muted, 1, true);
    } else {
        for (int i = 0; i < BleInspector::visible && ble->first() + i < scan.count; ++i) {
            const int index = ble->first() + i;
            const auto &entry = scan.reports[index];
            const bool selected = index == ble->selected();
            const int y = 33 + 25 * i;
            row.fill(9, y + 1, 222, 20, selected ? row.theme.selected_app_card : row.theme.app_card);
            outline(row, {8, y, 232, y + 22}, selected ? row.highlight : row.theme.border);
            char name[25]{}, rssi[18]{}, info[26]{};
            std::snprintf(name, sizeof name, "%.24s", entry.name[0] ? entry.name.data() : "(Sin nombre)");
            std::snprintf(rssi, sizeof rssi, "%d dBm", entry.rssi);
            std::snprintf(info, sizeof info, "%d UUID%s", entry.uuid_count, entry.more_uuids ? "+" : "");
            text(row, 15, y + 3, name, row.theme.text);
            text(row, 15, y + 12, entry.uuid_count ? info : "UUID no anunciado", row.theme.muted);
            text(row, 174, y + 7, entry.rssi == 127 ? "N/D" : rssi, selected ? row.highlight : row.theme.text);
        }
        char count[38]{};
        std::snprintf(count, sizeof count, "%d anuncios%s | RAM temporal", scan.count, scan.truncated ? "+" : "");
        text(row, 8, 109, count, row.theme.muted);
        key_hint(row, 83, details, "Detalle", row.highlight, row.theme.text, 122, 6);
    }
    if (status != Status::scanning && status != Status::fault) key_hint(row, 10, "OK", "Escanear", row.highlight, row.theme.text, 122, 6);
}

void wifi_screen(const Row &row, const UiState &state) noexcept {
    launcher_header(row, state.menu_demo_status);
    const auto *wifi = state.wifi;
    if (!wifi) return;
    constexpr auto aqua = rgb(105, 206, 219);
    const auto panel = row.theme.app_card;
    const auto selected_panel = row.custom_accent ? panel : row.theme.selected_app_card;
    const char *f2 = state.physical_keyboard ? "Fn+2" : "F2";
    const char *back = state.physical_keyboard ? "Fn+`" : "ESC";
    row.fill(8, 117, 224, 1, row.theme.text);
    const bool cancelable = !wifi->cleanup_fault() && wifi->cancelable();
    key_hint(row, cancelable ? 165 : 179, back, cancelable ? "Cancelar" : "Volver",
             row.highlight, row.theme.text, 122, 6);
    if (!wifi->available()) {
        text(row, 8, 17, "Inspector Wi-Fi", row.theme.text, 2);
        text(row, 120, 63, "Wi-Fi no disponible", row.theme.muted, 1, true);
        return;
    }
    if (wifi->cleanup_fault()) {
        text(row, 8, 17, "Inspector Wi-Fi", row.theme.text, 2);
        text(row, 120, 55, "Reinicio Wi-Fi requerido", row.theme.text, 1, true);
        text(row, 120, 72, "Radios bloqueadas", row.theme.muted, 1, true);
        return;
    }
    const auto &scan = wifi->scan();
    using View = WifiInspector::View;
    if (wifi->view() == View::connection) {
        wifi_connection_screen(row, state, *wifi);
        return;
    }
    if (wifi->view() == View::networks) {
        text(row, 8, 17, "Inspector Wi-Fi", row.theme.text, 2);
        text(row, 190, 20, state.menu_demo_status ? "DEMO" : "2.4 GHz", row.theme.muted);
        if (!scan.count) {
            text(row, 120, 65, wifi->scanning() ? "Escaneando..." : wifi->failed() ? "Error de escaneo" :
                 wifi->cancelled() ? "Escaneo cancelado" :
                 wifi->measured() ? "No se ven redes" : "Preparando Wi-Fi...", row.theme.muted, 1, true);
        } else {
            for (int i = 0; i < WifiInspector::visible && wifi->first() + i < scan.count; ++i) {
                const auto n = wifi->first() + i;
                const auto &ap = scan.points[n];
                const int y = 33 + i * 25;
                const bool selected = wifi->selected() == n;
                row.fill(9, y + 1, 222, 20, selected ? selected_panel : panel);
                outline(row, {8, y, 232, y + 22}, selected ? row.highlight : row.theme.border);
                char label[25]{}, rssi[16]{}, info[25]{};
                std::snprintf(label, sizeof label, "%.24s", ap.name[0] ? ap.name.data() : "(Sin nombre)");
                std::snprintf(rssi, sizeof rssi, "%d dBm", ap.rssi);
                std::snprintf(info, sizeof info, "%s  C%d", wifi_auth_label(ap.auth), ap.channel);
                text(row, 15, y + 3, label, row.theme.text);
                text(row, 15, y + 12, info, row.theme.muted);
                text(row, 174, y + 7, rssi, selected ? aqua : row.theme.text);
            }
            if (scan.count > WifiInspector::visible) {
                const int thumb = std::max(5, 72 * WifiInspector::visible / scan.count);
                row.fill(235, 33, 2, 72, row.theme.border);
                row.fill(235, 33 + (72 - thumb) * wifi->first() / (scan.count - WifiInspector::visible),
                         2, thumb, row.highlight);
            }
        }
        if (wifi->can_connect()) description(row, 8, 109, state.physical_keyboard ? "Fn+1 Conec. / Fn+3 Manual" : "F1 Conectar / F3 Manual", row.highlight);
        else if (wifi->can_manual_connect()) description(row, 8, 109, state.physical_keyboard ? "Fn+3 Red manual" : "F3 Red manual", row.highlight);
        else if (scan.count && wifi->cancelled()) description(row, 8, 109, "Escaneo cancelado", row.theme.muted);
        key_hint(row, 10, "OK", scan.count ? "Medir" : "Actualizar", row.highlight, row.theme.text, 122, 6);
        key_hint(row, 89, f2, "Canales", row.highlight, row.theme.text, 122, 6);
    } else if (wifi->view() == View::coverage) {
        text(row, 8, 17, "Medir cobertura", row.theme.text, 2);
        if (state.menu_demo_status) text(row, 200, 20, "DEMO", row.theme.muted);
        const auto &ap = wifi->target();
        char name[21]{}, signal[15]{};
        std::snprintf(name, sizeof name, "%.20s", ap.name[0] ? ap.name.data() : "(Sin nombre)");
        std::snprintf(signal, sizeof signal, "%d dBm", wifi->signal());
        text(row, 8, 34, name, aqua);
        text(row, 146, 34, wifi->signal() == WifiInspector::missing ? "Sin senal" : signal, row.highlight);
        const char *message = wifi->cancelled() ? "Escaneo cancelado" : wifi->paused() ? "En pausa" : wifi->failed() ? "Error de escaneo" :
                              wifi->scanning() ? "Actualizando..." : "Lecturas por escaneo";
        description(row, 8, 47, message, row.theme.muted);
        row.fill(9, 58, 222, 49, panel);
        outline(row, {8, 57, 232, 108}, row.theme.border);
        const auto position = [](int strength) { return 64 + (0 - strength) * 38 / 100; };
        for (const int value : {-25, -50, -75, -100}) {
            const int y = position(value);
            char scale[8]{};
            std::snprintf(scale, sizeof scale, "%d", value);
            text(row, 11, y - 3, scale, row.theme.muted);
            row.fill(38, y, 188, 1, row.theme.border);
        }
        for (int i = 0; i < wifi->reading_count(); ++i) {
            const int reading = wifi->reading(i);
            if (reading == WifiInspector::missing) continue;
            const int x = 225 - (wifi->reading_count() - 1 - i) * 6;
            row.fill(x - 1, position(reading), 3, 2, row.highlight);
            if (i > 0 && wifi->reading(i - 1) != WifiInspector::missing)
                row.line(x - 6, position(wifi->reading(i - 1)), x, position(reading), row.highlight);
        }
        key_hint(row, 10, "OK", wifi->paused() ? "Seguir" : "Pausar", row.highlight, row.theme.text, 122, 6);
        key_hint(row, 83, f2, "Reiniciar", row.highlight, row.theme.text, 122, 6);
    } else {
        text(row, 8, 17, "Canales Wi-Fi", row.theme.text, 2);
        text(row, 190, 20, state.menu_demo_status ? "DEMO" : "2.4 GHz", row.theme.muted);
        text(row, 8, 34, "Solapamiento estimado", row.theme.text);
        if (wifi->scanning() || wifi->failed() || wifi->cancelled())
            description(row, 172, 36, wifi->scanning() ? "ESCANEO" : wifi->failed() ? "ERROR" : "Cancelado",
                        row.theme.muted);
        row.fill(9, 46, 222, 37, panel);
        outline(row, {8, 45, 232, 84}, row.theme.border);
        int peak = 1;
        for (int ch = 1; ch <= 13; ++ch) peak = std::max(peak, wifi->overlap(ch));
        row.fill(13, 73, 213, 1, row.theme.border);
        static constexpr const char *numbers[] = {"1", "2", "3", "4", "5", "6", "7",
                                                   "8", "9", "10", "11", "12", "13"};
        for (int ch = 1; ch <= 13; ++ch) {
            const int x = 17 + (ch - 1) * 16;
            const auto ink = ch == wifi->channel() ? row.highlight : aqua;
            const int height = wifi->overlap(ch) * 23 / peak;
            if (height) row.fill(x - 3, 73 - height, 7, height, ink);
            text(row, x - (ch < 10 ? 2 : 5), 75, numbers[ch - 1],
                 ch == wifi->channel() ? row.highlight : row.theme.muted);
        }
        char channel[24]{}, busy[12]{};
        std::snprintf(channel, sizeof channel, "Ocupacion: canal %d", wifi->channel());
        const int percent = wifi->occupancy();
        std::snprintf(busy, sizeof busy, "%d%%", percent);
        row.fill(9, 90, 222, 22, selected_panel);
        outline(row, {8, 89, 232, 113}, row.theme.border);
        text(row, 14, 93, channel, row.theme.text);
        description(row, 14, 104, percent >= 0 ? "Dato del router" : "Sin dato del router", row.theme.muted);
        text(row, percent >= 0 ? 191 : 147, 94, percent >= 0 ? busy : "No disponible", row.highlight);
        constexpr int x = 10, top = 122;
        const int prefix = state.physical_keyboard ? 12 : 0;
        outline(row, {x, top, x + prefix + 24, top + 9}, row.highlight);
        if (prefix) description(row, x + 3, top + 2, "Fn+", row.highlight);
        const int arrow = x + 4 + prefix;
        row.line(arrow + 2, top + 2, arrow, top + 4, row.highlight);
        row.line(arrow, top + 4, arrow + 2, top + 6, row.highlight);
        row.line(arrow, top + 4, arrow + 5, top + 4, row.highlight);
        row.line(arrow + 13, top + 2, arrow + 15, top + 4, row.highlight);
        row.line(arrow + 15, top + 4, arrow + 13, top + 6, row.highlight);
        row.line(arrow + 10, top + 4, arrow + 15, top + 4, row.highlight);
        description(row, x + prefix + 30, top + 2, "Canal", row.theme.text);
        key_hint(row, 91, "OK", "Actualizar", row.highlight, row.theme.text, 122, 6);
    }
}

} // namespace basalt::render_detail
