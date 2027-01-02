#include "basalt/shell.hpp"
#include "basalt/system_identity.hpp"
#include "card_preview.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include <new>
#include <ctime>
#include <iterator>

namespace basalt {
namespace {
constexpr struct Command {
    std::string_view name, spanish, usage, summary;
    std::string_view canonical{};
    const char* example = nullptr;
    constexpr std::string_view operation() const noexcept { return canonical.empty() ? name : canonical; }
} commands[] = {
    {"help", "ayuda", "help [comando]", "Ayuda general o de un comando"},
    {"clear", "limpiar", "clear", "Limpia la pantalla"},
    {"history", "historial", "history", "Muestra comandos recientes"},
    {"pwd", "ruta", "pwd", "Muestra la ruta actual"},
    {"ls", "listar", "ls [-l] [ruta]", "Lista un directorio"},
    {"cd", "ir", "cd ruta", "Cambia de directorio"},
    {"cat", "leer", "cat ruta", "Lee un archivo de texto"},
    {"head", "inicio", "head [-n N] ruta", "Vista previa de un archivo"},
    {"more", "paginar", "more ruta", "Lee por paginas; Enter avanza"},
    {"hex", "hexadecimal", "hex ruta", "Inspecciona bytes en hexadecimal"},
    {"df", "espacio", "df", "Espacio total y libre en /sd"},
    {"mkdir", "carpeta", "mkdir ruta", "Crea un directorio en /sd"},
    {"touch", "crear", "touch ruta", "Crea un archivo vacio en /sd"},
    {"cp", "copiar", "cp origen destino", "Copia sin sobrescribir"},
    {"mv", "mover", "mv origen destino", "Mueve sin sobrescribir"},
    {"rm", "borrar", "rm ruta", "Borra un archivo con permiso"},
    {"status", "estado", "status", "Bateria, memoria y SD"},
    {"net", "net", "net diag", "Estado local / red diagnostico"},
    {"ifconfig", "red", "ifconfig [-a|ifN]", "Interfaces IPv4 en solo lectura"},
    {"ping", "eco", "ping [-c N] [-W s] IPv4", "1-10 ecos, espera de 1-3 s"},
    {"ssh", "conectar", "ssh usuario@IP [-p puerto]", "Abre SSH con clave y huella fija"},
    {"brightness", "brillo", "brightness [10-100]", "Consulta o cambia el brillo"},
    {"open", "abrir", "open archivos", "Abre Archivos"},
    {"lock", "bloquear", "lock", "Bloquea la pantalla"},
    {"poweroff", "apagar", "poweroff", "Apaga tras confirmacion"},
    {"note", "nota", "note \"texto\"", "Anade una nota en /sd"},
    {"find", "buscar", "find nombre [ruta]", "Busca archivos por nombre", {}, " nota /sd"},
    {"grep", "filtrar", "grep [-in] texto archivo", "Busca texto literal por linea"},
    {"sysinfo", "teide", "sysinfo", "El Teide y datos del sistema"},
    {"tail", "final", "tail [-n N] ruta", "Ultimas filas de un archivo"},
    {"wc", "contar", "wc -l ruta", "Cuenta saltos de linea"},
    {"less", "ver", "less ruta", "Ver archivo sin modificarlo", {}, " /sd/docs/nota.txt"},
    {"edit", "editar", "edit ruta", "Editar archivo de texto", {}, " /sd/docs/nota.txt"},
    {"rmdir", "borrardir", "rmdir ruta", "Borra solo carpetas vacias"},
    {"exit", "salir", "exit", "Vuelve al menu"},
    {"tree", "arbol", "tree [ruta]", "Arbol de carpetas, max. 4 niveles"},
    {"stat", "detalle", "stat ruta", "Tipo y tamano del archivo"},
    {"du", "tamano", "du [ruta]", "Suma bytes de datos en la ruta"},
    {"rename", "renombrar", "rename origen destino", "Mueve sin sobrescribir"},
    {"echo", "mostrar", "echo texto", "Muestra texto"},
    {"date", "fecha", "date [zone|set|clear]", "UTC, hora local y fuente"},
    {"uptime", "actividad", "uptime", "Tiempo desde arranque"},
    {"sleep", "esperar", "sleep segundos", "Espera 0-60 s; Esc cancela"},
    {"sort", "ordenar", "sort ruta", "Ordena hasta 32 lineas"},
    {"uniq", "unicos", "uniq ruta", "Quita duplicados consecutivos"},
    {"diff", "comparar", "diff archivoA archivoB", "Compara en la misma posicion"},
    {"calc", "calcular", "calc expresion", "Aritmetica entera + - * / %"},
    {"checksum", "huella", "checksum ruta", "CRC32; no es criptografico"},
    {"version", "version", "version", "Version de Basalt OS"},
    {"reboot", "reiniciar", "reboot", "Reinicia tras confirmacion"},
    {"monitor", "recursos", "monitor", "Abre el monitor de recursos"},
    {"events", "eventos", "events [pagina]", "Registro RAM del sistema"},
    {"peren", "peren", "peren", "Peren en ASCII"},
    {"basalto", "basalto", "basalto", "Version de Basalt OS", "version"},
    {"magma", "magma", "magma", "Temperatura interna disponible"},
    {"caldera", "caldera", "caldera", "Abre el monitor de recursos", "monitor"},
    {"aliseo", "aliseo", "aliseo", "Estado local sin enviar trafico"},
    {"tabaiba", "tabaiba", "tabaiba [10-100]", "Brillo y estado del ahorro"},
    {"tajinaste", "tajinaste", "tajinaste [tema|opcion]", "Temas, color, arte y guardado"},
    {"gofio", "gofio", "gofio", "Un detalle de Canarias"},
    {"chacho", "chacho", "chacho", "Saludo canario"},
    {"alias", "alias", "alias [nombre comando]", "Alias locales de solo lectura"},
    {"unalias", "quitaralias", "unalias nombre", "Quita un alias local"},
    {"set", "variable", "set nombre valor", "Variable local; echo $nombre"},
    {"unset", "quitarvar", "unset nombre", "Quita una variable local"},
    {"integrity", "integridad", "integrity ruta [ref] | apps", "SHA-256; referencia no firma", {}, " /sd/docs/nota.txt"},
};

constexpr bool valid_catalogue() noexcept {
    for (const auto &a : commands) {
        if (a.name.empty() || a.spanish.empty() ||
            a.usage.substr(0, a.name.size()) != a.name ||
            (a.usage.size() > a.name.size() && a.usage[a.name.size()] != ' ') ||
            a.usage.size() > Shell::columns || a.summary.size() > Shell::columns ||
            a.name.size() + 3 + a.spanish.size() > Shell::columns) return false;
        for (const auto &b : commands) {
            if (&a == &b) break;
            if (a.name == b.name || a.name == b.spanish ||
                a.spanish == b.name || a.spanish == b.spanish) return false;
        }
    }
    return true;
}
static_assert(valid_catalogue() && std::size(commands) < 255);

int palette_rank(const Command& item, std::string_view query) noexcept {
    if (query.empty()) return 0;
    if (item.name == query || item.spanish == query) return 0;
    if (item.name.substr(0, query.size()) == query ||
        item.spanish.substr(0, query.size()) == query) return 1;
    if (item.name.find(query) != query.npos || item.spanish.find(query) != query.npos) return 2;
    // The canonical summaries are ASCII; compare them without allocating a lowercased copy.
    const auto contains = [query](std::string_view source) {
        const auto lower = [](char ch) { return ch >= 'A' && ch <= 'Z' ? ch + ('a' - 'A') : ch; };
        return std::search(source.begin(), source.end(), query.begin(), query.end(),
                           [&](char lhs, char rhs) { return lower(lhs) == rhs; }) != source.end();
    };
    if (!contains(item.summary) && !contains(item.usage)) return -1;
    // Surface the common open/edit/search actions before secondary file operations.
    return item.name == "less" || item.name == "edit" || item.name == "find" ? 3 : 4;
}

// The original name identifies the operation. Arguments stay in the input buffer.
const Command *lookup(std::string_view word) noexcept {
    for (const auto &item : commands)
        if (word == item.name || word == item.spanish) return &item;
    return nullptr;
}

void pair_line(Shell::Line &line, const Command &item) noexcept {
    std::snprintf(line.value.data(), line.value.size(), item.name == item.spanish ? "%s" : "%s / %s",
                  item.name.data(), item.spanish.data());
}

bool starts_with(std::string_view value, std::string_view prefix) noexcept {
    return value.substr(0, prefix.size()) == prefix;
}

bool parse_number(std::string_view text, unsigned limit, unsigned &number) noexcept {
    number = 0;
    if (text.empty()) return false;
    for (const char digit : text) {
        if (digit < '0' || digit > '9') return false;
        const auto value = static_cast<unsigned>(digit - '0');
        if (value > limit || number > (limit - value) / 10) return false;
        number = number * 10 + value;
    }
    return true;
}

void format_ip(Shell::Line &line, const char *label, IPv4 ip) noexcept {
    std::snprintf(line.value.data(), Shell::columns + 1, "%s %u.%u.%u.%u", label,
                  unsigned(ip[0]), unsigned(ip[1]), unsigned(ip[2]), unsigned(ip[3]));
}

bool reads_file(std::string_view verb) noexcept {
    return verb == "less" || verb == "cat" || verb == "head" || verb == "more" ||
           verb == "tail" || verb == "hex";
}

// Parse one explicit argument. Whitespace in a name must be quoted.
bool take_argument(std::string_view &remaining, std::string_view &arg, bool allow_dash = false) noexcept {
    while (!remaining.empty() && remaining.front() == ' ') remaining.remove_prefix(1);
    if (remaining.empty()) return false;
    const bool quote = remaining.front() == '"';
    if (quote) remaining.remove_prefix(1);
    const auto end = remaining.find(quote ? '"' : ' ');
    if (quote && end == remaining.npos) return false;
    arg = remaining.substr(0, end);
    remaining.remove_prefix(arg.size() + (quote ? 1 : 0));
    if (arg.empty() || (!allow_dash && arg.front() == '-') || arg.find('"') != arg.npos ||
        (!remaining.empty() && remaining.front() != ' ')) return false;
    while (!remaining.empty() && remaining.front() == ' ') remaining.remove_prefix(1);
    return true;
}

bool find_pipe(std::string_view command, std::size_t &split) noexcept {
    bool quoted = false;
    split = command.npos;
    for (std::size_t i = 0; i < command.size(); ++i) {
        if (command[i] == '"') quoted = !quoted;
        if (quoted || command[i] != '|' || (i && command[i - 1] != ' ') ||
            (i + 1 < command.size() && command[i + 1] != ' ')) continue;
        if (split != command.npos) return false;
        split = i;
    }
    return !quoted || (split == command.npos && command.find('|') == command.npos);
}

bool pipe_filter(const Command &command) noexcept {
    return command.name == "grep" || command.name == "wc";
}

// Resolve a single read-only pipe into views of the original input. Never run the producer.
bool parse_pipe(std::string_view command, std::string_view &verb, std::string_view &args,
                std::string_view &source) noexcept {
    std::size_t split;
    if (!find_pipe(command, split)) return false;
    if (split == command.npos) return true;
    if (verb != "cat") return false;
    auto left = command.substr(0, split);
    left.remove_prefix(command.find(' '));
    if (!take_argument(left, source) || !left.empty()) return false;
    args = command.substr(split + 1);
    while (!args.empty() && args.front() == ' ') args.remove_prefix(1);
    const auto end = args.find(' ');
    if (end == args.npos) return false;
    const auto *sink = lookup(args.substr(0, end));
    if (!sink || !pipe_filter(*sink)) return false;
    verb = sink->name;
    args.remove_prefix(end);
    return true;
}

const char *message(Card::Error error) noexcept {
    using Error = Card::Error;
    switch (error) {
    case Error::missing: return "Sin tarjeta SD";
    case Error::absent: return "No existe la ruta";
    case Error::not_directory: return "No es un directorio";
    case Error::is_directory: return "Es un directorio";
    case Error::invalid: return "Ruta no valida";
    case Error::too_long: return "Ruta demasiado larga";
    case Error::too_large: return "Archivo demasiado grande";
    case Error::io: return "Error de lectura de la SD";
    case Error::binary: return "Archivo no es texto legible";
    case Error::exists: return "Destino ya existe; no se cambia";
    case Error::read_only: return "Solo lectura fuera de la SD demo";
    case Error::full: return "Tarjeta SD llena";
    case Error::write_io: return "Error de escritura en la SD";
    case Error::not_empty: return "Carpeta no vacia";
    case Error::none: return "";
    }
    return "";
}

// Serialized values are IDs into this immutable, explicit allowlist.
// The on-disk format does not have any way to represent arbitrary command text.
constexpr std::string_view durable_history[] = {
    "pwd", "ruta", "ls", "listar", "status", "estado",
    "sysinfo", "teide", "df", "espacio", "help", "ayuda"
};

std::uint8_t history_id(std::string_view raw) noexcept {
    for (std::size_t i = 0; i < std::size(durable_history); ++i)
        if (raw == durable_history[i]) return static_cast<std::uint8_t>(i + 1);
    return 0;
}

std::uint32_t history_checksum(const HistoryStore::Record &record) noexcept {
    std::uint32_t sum = 2166136261u;
    for (std::size_t i = 0; i < record.size() - 4; ++i)
        sum = (sum ^ record[i]) * 16777619u;
    return sum;
}

bool valid_history(const HistoryStore::Record &data) noexcept {
    if (data[0] != 'B' || data[1] != 'S' || data[2] != 'H' ||
        data[3] != 1 || data[4] > HistoryStore::slots) return false;
    for (unsigned i = 0; i < HistoryStore::slots; ++i) {
        const auto id = data[5 + i];
        if (i < data[4]) {
            if (!id || id > std::size(durable_history) || (i && id == data[4 + i])) return false;
        } else if (id) return false;
    }
    std::uint32_t stored = 0;
    for (int i = 0; i < 4; ++i)
        stored |= std::uint32_t(data[data.size() - 4 + i]) << (8 * i);
    return stored == history_checksum(data);
}

bool private_arguments(std::string_view verb, std::string_view command) noexcept {
    if (verb == "ssh" || verb == "note" || verb == "grep" || verb == "find" || verb == "set" || verb == "integrity") return true;
    constexpr std::string_view markers[] = {
        "password=", "passwd=", "secret=", "token=", "api_key=", "apikey=", "clave=",
        "--password", "--token", "--secret", "--api-key", "authorization:"
    };
    for (auto marker : markers) {
        for (std::size_t i = 0; i + marker.size() <= command.size(); ++i) {
            std::size_t n = 0;
            while (n < marker.size()) {
                auto ch = command[i + n];
                if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + ('a' - 'A'));
                if (ch != marker[n]) break;
                ++n;
            }
            if (n == marker.size()) return true;
        }
    }
    return false;
}
} // namespace

void Shell::follow_cursor() noexcept {
    first_visible_ = std::clamp(first_visible_, std::max(0, cursor_ - visible_input),
                               std::min(cursor_, std::max(0, length_ - visible_input)));
}

bool Shell::type(char16_t ch) noexcept {
    if (ssh_active_) return false;
    if (ch < 32 || ch > 126) return false;
    if (palette_active()) {
        if (history_query_size_ == history_query_limit) return false;
        if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
        history_query_[history_query_size_++] = static_cast<char>(ch);
        history_query_[history_query_size_] = 0;
        refresh_palette();
        return true;
    }
    if (history_search_active_) {
        if (history_query_size_ == history_query_limit) return false;
        history_query_[history_query_size_++] = static_cast<char>(ch);
        history_query_[history_query_size_] = 0;
        refresh_history_match(true, true);
        return true;
    }
    if (length_ == capacity) return false;
    dismiss_suggestions();
    std::memmove(input_.data() + cursor_ + 1, input_.data() + cursor_, length_ - cursor_ + 1);
    input_[cursor_++] = static_cast<char>(ch);
    ++length_;
    follow_cursor();
    return true;
}

bool Shell::backspace() noexcept {
    if (palette_active()) {
        if (!history_query_size_) return false;
        history_query_[--history_query_size_] = 0;
        refresh_palette();
        return true;
    }
    if (history_search_active_) {
        if (!history_query_size_) return false;
        history_query_[--history_query_size_] = 0;
        refresh_history_match(true, true);
        return true;
    }
    const bool dismissed = dismiss_suggestions();
    if (!cursor_) return dismissed;
    std::memmove(input_.data() + cursor_ - 1, input_.data() + cursor_, length_ - cursor_ + 1);
    --cursor_;
    --length_;
    follow_cursor();
    return true;
}

bool Shell::move(bool right) noexcept {
    if (history_search_active_) return false;
    const bool dismissed = dismiss_suggestions();
    if (right ? cursor_ == length_ : cursor_ == 0) return dismissed;
    cursor_ += right ? 1 : -1;
    follow_cursor();
    return true;
}



int Shell::word_boundary(bool right) const noexcept {
    int index = cursor_;
    // Whitespace-delimited editing, independent of the command parser.
    if (right) {
        while (index < length_ && input_[index] == ' ') ++index;
        while (index < length_ && input_[index] != ' ') ++index;
    } else {
        while (index && input_[index - 1] == ' ') --index;
        while (index && input_[index - 1] != ' ') --index;
    }
    return index;
}

bool Shell::move_boundary(bool end) noexcept {
    if (history_search_active_) return false;
    const bool dismissed = dismiss_suggestions();
    const int next = end ? length_ : 0;
    if (next == cursor_) return dismissed;
    cursor_ = next;
    follow_cursor();
    return true;
}

bool Shell::move_word(bool right) noexcept {
    if (history_search_active_) return false;
    const bool dismissed = dismiss_suggestions();
    const auto next = word_boundary(right);
    if (next == cursor_) return dismissed;
    cursor_ = next;
    follow_cursor();
    return true;
}

bool Shell::erase_word(bool right) noexcept {
    if (history_search_active_) return false;
    const bool dismissed = dismiss_suggestions();
    const int edge = word_boundary(right);
    if (edge == cursor_) return dismissed;
    const int low = std::min(cursor_, edge), high = std::max(cursor_, edge);
    std::memmove(input_.data() + low, input_.data() + high, length_ - high + 1);
    length_ -= high - low;
    cursor_ = low;
    follow_cursor();
    return true;
}

const Shell::Input& Shell::history_at(int offset) const noexcept {
    return history_[(history_next_ + history_limit - offset) % history_limit];
}

void Shell::wipe_history() noexcept {
    for (auto &entry : history_) entry.fill(0);
    draft_.fill(0);
    count_ = offset_ = history_next_ = draft_cursor_ = 0;
    for (auto &entry : scrollback_) entry.value.fill(0);
    scroll_next_ = scroll_count_ = scroll_offset_ = 0;
    submitted_.fill(0);
    cancel_history_search();
}

void Shell::remember(std::string_view command) noexcept {
    if (!history_enabled_ || (count_ && command == std::string_view(history_at(1).data()))) return;
    auto &entry = history_[history_next_];
    const auto n = command.copy(entry.data(), capacity);
    entry[n] = 0;
    history_next_ = (history_next_ + 1) % history_limit;
    if (count_ < history_limit) ++count_;
}

void Shell::refresh_history_match(bool newest, bool older) noexcept {
    int pos = newest || !history_match_ ? (older ? 1 : count_) : history_match_ + (older ? 1 : -1);
    history_match_ = 0;
    const std::string_view query(history_query_.data(), history_query_size_);
    for (int i = 0; i < count_; ++i) {
        if (pos > count_) pos = 1;
        if (pos < 1) pos = count_;
        if (std::string_view(history_at(pos).data()).find(query) != query.npos) {
            history_match_ = static_cast<unsigned char>(pos);
            break;
        }
        pos += older ? 1 : -1;
    }
}

bool Shell::open_palette() noexcept {
    if (confirming_remove() || confirming_poweroff() || ssh_active() || ping_pending() ||
        searching() || utility_pending() || interface_page_ || (paging_ && !catalogue())) return false;
    cancel_history_search();
    dismiss_suggestions();
    history_query_.fill(0);
    history_query_size_ = 0;
    refresh_palette();
    return true;
}

bool Shell::close_palette() noexcept {
    if (!palette_active()) return false;
    palette_selected_ = 255;
    palette_count_ = 0;
    history_query_.fill(0);
    history_query_size_ = 0;
    return true;
}

void Shell::refresh_palette() noexcept {
    std::string_view query(history_query_.data(), history_query_size_);
    palette_count_ = 0;
    for (const auto& item : commands) if (palette_rank(item, query) >= 0) ++palette_count_;
    palette_selected_ = 0;
}

bool Shell::move_palette(int delta) noexcept {
    if (!palette_active() || !palette_count_) return false;
    const auto next = std::clamp(palette_selected_ + delta, 0, palette_count_ - 1);
    if (next == palette_selected_) return false;
    palette_selected_ = static_cast<std::uint8_t>(next);
    return true;
}

int Shell::catalogue_count() noexcept { return static_cast<int>(std::size(commands)); }
Shell::CommandHit Shell::catalogue_hit(int index) noexcept {
    if(index < 0 || index >= catalogue_count()) return {};
    const auto& item = commands[index];
    return {item.name.data(), item.name == item.spanish ? nullptr : item.spanish.data(),
        item.summary.data(), item.usage.data()+item.name.size(), item.example};
}

Shell::CommandHit Shell::palette_hit(int index) const noexcept {
    if (!palette_active() || index < 0 || index >= palette_count_) return {};
    std::string_view query(history_query_.data(), history_query_size_);
    for (int rank = 0; rank <= 4; ++rank) {
        for (const auto& item : commands) {
            if (palette_rank(item, query) != rank || index-- != 0) continue;
            const bool english = item.name == query || (item.spanish != query && !query.empty() &&
                item.name.find(query) != query.npos && item.spanish.find(query) == query.npos);
            const auto args = item.usage.data() + item.name.size();
            return {english ? item.name.data() : item.spanish.data(),
                    item.name == item.spanish ? nullptr : (english ? item.spanish.data() : item.name.data()),
                    item.summary.data(), args, item.example};
        }
    }
    return {};
}

bool Shell::accept_palette() noexcept {
    const auto hit = palette_hit(palette_selected());
    if (!hit.name) return false;
    // Fill the normal input only. Never dispatch or record a command here.
    close_palette();
    follow_output();
    offset_ = draft_cursor_ = 0;
    draft_.fill(0);
    input_.fill(0);
    const auto size = std::string_view(hit.name).copy(input_.data(), capacity - 1);
    length_ = static_cast<int>(size);
    if (*hit.arguments) input_[length_++] = ' ';
    cursor_ = length_;
    first_visible_ = 0;
    follow_cursor();
    return true;
}

bool Shell::history_search(bool older) noexcept {
    if (palette_active()) return false;
    if (!history_enabled_ || confirming_remove() || confirming_poweroff() || ssh_active()) return false;
    dismiss_suggestions();
    const bool fresh = !history_search_active_;
    history_search_active_ = true;
    refresh_history_match(fresh, older);
    return true;
}

const char* Shell::history_match() const noexcept {
    return history_match_ ? history_at(history_match_).data() : "";
}

bool Shell::cancel_history_search() noexcept {
    if (!history_search_active_) return false;
    history_query_.fill(0);
    history_query_size_ = history_match_ = 0;
    history_search_active_ = false;
    return true;
}

bool Shell::accept_history_search() noexcept {
    if (!history_search_active_) return false;
    if (history_match_) {
        if (!offset_) { draft_ = input_; draft_cursor_ = cursor_; }
        offset_ = history_match_;
        input_ = history_at(offset_);
        length_ = cursor_ = static_cast<int>(std::strlen(input()));
        follow_cursor();
    }
    return cancel_history_search();
}

void Shell::record_persistent(std::string_view raw) noexcept {
    if (!history_persistent_) return;
    const auto id = history_id(raw);
    if (!id || (history_id_count_ && history_ids_[history_id_count_ - 1] == id)) return;

    auto ids = history_ids_;
    auto count = history_id_count_;
    if (count == ids.size()) {
        for (std::size_t i = 1; i < ids.size(); ++i) ids[i - 1] = ids[i];
        --count;
    }
    ids[count++] = id;
    HistoryStore::Record data{'B','S','H',1,count};
    std::copy(ids.begin(), ids.end(), data.begin() + 5);
    const auto checksum = history_checksum(data);
    for (int i = 0; i < 4; ++i)
        data[data.size() - 4 + i] = static_cast<std::uint8_t>(checksum >> (8 * i));
    if (history_store_->write(data)) {
        history_ids_ = ids;
        history_id_count_ = count;
        history_io_error_ = false;
    } else {
        history_io_error_ = true;
    }
}

bool Shell::set_start_directory(std::string_view path) noexcept {
    if (path == "/") { cwd_ = {'/'}; return true; }
    Card::Path resolved{};
    Card::Info info{};
    if (card_.locate(Card::Path{'/'}, path, resolved, info) != Card::Error::none || !info.directory) return false;
    cwd_ = resolved;
    return true;
}

HistoryStore::Read Shell::restore_saved_history() noexcept {
    if (!history_enabled_ || !history_store_) return HistoryStore::Read::io;
    if (history_persistent_) return history_io_error_ ? HistoryStore::Read::io : HistoryStore::Read::ready;
    HistoryStore::Record data{};
    const auto result = history_store_->read(data);
    if (result == HistoryStore::Read::io || result == HistoryStore::Read::invalid) return result;
    if (result == HistoryStore::Read::ready && !valid_history(data)) return HistoryStore::Read::invalid;
    history_ids_.fill(0);
    history_id_count_ = result == HistoryStore::Read::ready ? data[4] : 0;
    for (unsigned i = 0; i < history_id_count_; ++i) history_ids_[i] = data[5 + i];
    // Merge oldest-to-newest external records beneath this session's draft list.
    for (int i = history_id_count_ - 1; i >= 0 && count_ < history_limit; --i) {
        const auto text = durable_history[history_ids_[i] - 1];
        if (count_ && text == std::string_view(history_at(count_).data())) continue;
        auto &entry = history_[(history_next_ + history_limit - count_ - 1) % history_limit];
        const auto n = text.copy(entry.data(), capacity);
        entry[n] = 0;
        ++count_;
    }
    history_persistent_ = true;
    history_io_error_ = false;
    return result;
}

void Shell::enable_persistence() noexcept {
    if (!history_enabled_ || !history_store_) return print("Guardado no disponible");
    const auto result = restore_saved_history();
    if (result == HistoryStore::Read::io) return print("Error de historial guardado");
    if (result == HistoryStore::Read::invalid) return print("Historial guardado no valido");
    print("Guardado activo");
}

bool Shell::erase_persistence() noexcept {
    history_ids_.fill(0);
    history_id_count_ = 0;
    history_io_error_ = history_store_ && !history_store_->erase();
    if (history_io_error_) history_persistent_ = false;
    return !history_io_error_;
}

bool Shell::history_control(std::string_view args) noexcept {
    while (!args.empty() && args.front() == ' ') args.remove_prefix(1);
    if (args.empty()) return false;
    if (args == "on" || args == "activar") {
        history_enabled_ = true;
        print("Historial activo");
    } else if (args == "off" || args == "desactivar") {
        history_enabled_ = history_persistent_ = false;
        wipe_history();
        print(erase_persistence() ? "Historial desactivado" : "Inactivo; no se pudo borrar");
    } else if (args == "clear" || args == "borrar") {
        wipe_history();
        print(erase_persistence() ? "Historial borrado" : "No se pudo borrar el guardado");
    } else if (args == "save" || args == "guardar") {
        enable_persistence();
    } else if (args == "no-save" || args == "no-guardar") {
        history_persistent_ = false;
        print(erase_persistence() ? "Guardado desactivado" : "Inactivo; no se pudo borrar");
    } else if (args == "clear-saved" || args == "borrar-guardado") {
        print(erase_persistence() ? "Historial guardado borrado" : "No se pudo borrar el guardado");
    } else {
        output_ = ShellOutput::error;
        print("history: on off clear save\nno-save clear-saved");
    }
    return true;
}


bool Shell::dismiss_suggestions() noexcept {
    if (!suggestion_count_) return false;
    suggestion_count_ = suggestion_selected_ = suggestion_common_ = 0;
    suggestion_more_ = false;
    return true;
}

bool Shell::move_suggestion(bool down) noexcept {
    if (!suggestion_count_) return false;
    suggestion_selected_ = static_cast<unsigned char>(
        (suggestion_selected_ + (down ? 1 : suggestion_count_ - 1)) % suggestion_count_);
    return true;
}

bool Shell::apply_completion(int start, int end, std::string_view replacement) noexcept {
    const auto size = static_cast<int>(replacement.size());
    const int next_length = start + size + length_ - end;
    if (next_length > capacity) return false;
    const bool changed = cursor_ != start + size || size != end - start ||
                         replacement != std::string_view(input() + start, size);
    std::memmove(input_.data() + start + size, input() + end, length_ - end + 1);
    replacement.copy(input_.data() + start, replacement.size());
    length_ = next_length;
    cursor_ = start + size;
    follow_cursor();
    return changed;
}

bool Shell::accept_suggestion() noexcept {
    if (!suggestion_count_) return false;
    apply_completion(suggestion_begin_, suggestion_end_, suggestions_[suggestion_selected_].data());
    dismiss_suggestions();
    return true;
}

// One completion pass. Views borrow the input until finish() applies the result.
// The existing Shell suggestion slots remain the only retained candidates.
struct Shell::Completion {
    Shell &shell;
    std::string_view full, typed, arg;
    int count = 0;
    std::size_t common = 0;
    bool overflow = false, scan_complete = true;

    void add(std::string_view name, std::string_view directory = {},
             bool quote = false, bool descend = false, bool to_end = false) noexcept;
    void offer(std::string_view name) noexcept {
        if (starts_with(name, arg)) add(name);
    }
    void catalogue(bool filter, bool spanish) noexcept;
    bool arguments(std::string_view verb, bool filter) noexcept;
    bool paths(bool directories) noexcept;
    bool finish() noexcept;
};

void Shell::Completion::add(std::string_view name, std::string_view directory,
                            bool quote, bool descend, bool to_end) noexcept {
    // Find the original token's end even when the caret is in the middle.
    const auto from = typed.size() - arg.size();
    auto end = to_end ? full.size() : full.find(' ', from);
    if (from < full.size() && full[from] == '"') {
        const auto close = full.find('"', from + 1);
        end = close == full.npos ? full.size() : close + 1;
        if (end < full.size() && full[end] != ' ') return;
    }
    if (end == full.npos) end = full.size();
    if (from == typed.size() && end > from) return; // Do not guess at an untouched token.
    const bool trailing_tokens = end < full.size();
    const bool closing_quote = quote && (!descend || trailing_tokens);
    const bool separator = !trailing_tokens && !descend && !closing_quote;
    const auto size = directory.size() + name.size() + quote + descend + closing_quote + separator;
    if (from + size + full.size() - end > std::size_t(capacity)) { scan_complete = false; return; }

    Input candidate{};
    auto out = candidate.begin();
    if (quote) *out++ = '"';
    if (!directory.empty()) out = std::copy(directory.begin(), directory.end(), out);
    out = std::copy(name.begin(), name.end(), out);
    if (descend) *out++ = '/';
    if (closing_quote) *out++ = '"';
    if (separator) *out = ' ';

    if (!count) {
        common = size;
        shell.suggestion_begin_ = static_cast<unsigned char>(from);
        shell.suggestion_end_ = static_cast<unsigned char>(end);
    } else {
        const auto boundary = std::min(common, size);
        common = 0;
        while (common < boundary && shell.suggestions_[0][common] == candidate[common]) ++common;
    }
    if (count < suggestion_limit) shell.suggestions_[count++] = candidate;
    else overflow = true;
}

void Shell::Completion::catalogue(bool filter, bool spanish) noexcept {
    if (const auto *exact = lookup(arg); exact && (!filter || pipe_filter(*exact))) {
        offer(arg);
    } else {
        for (const auto &command : commands) {
            if (filter && !pipe_filter(command)) continue;
            // Keep one spelling per operation, as in the original completion.
            if (arg.empty()) {
                offer(spanish ? command.spanish : command.name);
            } else if (starts_with(command.spanish, arg)) offer(command.spanish);
            else offer(command.name);
        }
        if (!filter) for (const auto &slot : shell.aliases_) if (slot.target) offer(slot.name.data());
    }
}

bool Shell::Completion::arguments(std::string_view verb, bool filter) noexcept {
    const auto consume = [&](std::string_view &value, bool allow_dash = false) noexcept {
        // A complete previous token must end before the caret, not at it.
        return take_argument(arg, value, allow_dash) && (!arg.empty() || typed.back() == ' ');
    };
    bool path = false, directories = false;
    if (verb == "open") {
        offer("archivos");
    } else if (verb == "grep") {
        bool ignore_case = false, numbers = false, stop_flags = false;
        while (!stop_flags && !arg.empty() && arg.front() == '-') {
            if (arg.find(' ') == arg.npos) {
                if (!ignore_case) offer("-i");
                if (!numbers) offer("-n");
                if (!ignore_case && !numbers) { offer("-in"); offer("-ni"); }
                offer("--");
                break;
            }
            std::string_view flag;
            if (!consume(flag, true)) return false;
            if (flag == "--") { stop_flags = true; break; }
            if (flag.size() < 2) return false;
            for (const char option : flag.substr(1)) {
                if (option == 'i' && !ignore_case) ignore_case = true;
                else if (option == 'n' && !numbers) numbers = true;
                else return false;
            }
        }
        if (!count && (stop_flags || arg.empty() || arg.front() != '-') && !filter) {
            std::string_view pattern;
            path = consume(pattern, true);
        }
    } else if (verb == "find") {
        std::string_view pattern;
        path = consume(pattern, true);
        directories = true;
    } else if (verb == "wc" || ((verb == "ls" || verb == "head" || verb == "tail") &&
                               !arg.empty() && arg.front() == '-')) {
        const bool number = verb == "head" || verb == "tail";
        const std::string_view expected = number ? "-n" : "-l";
        if (arg.find(' ') == arg.npos) {
            offer(expected);
        } else {
            std::string_view flag, value;
            unsigned n;
            if (!consume(flag, true) || flag != expected ||
                (number && (!consume(value) || !parse_number(value, ShellSearch::text_line_limit, n))))
                return false;
            path = !filter;
            directories = verb == "ls";
        }
    } else if (!filter) {
        directories = verb == "cd" || verb == "ls" || verb == "rmdir" || verb == "tree";
        path = directories || reads_file(verb) || verb == "edit" || verb == "stat" ||
               verb == "du" || verb == "sort" || verb == "uniq" || verb == "checksum" || verb == "integrity";
        if (verb == "diff" || verb == "rename" || verb == "integrity") {
            std::string_view operand;
            const auto initial = arg;
            path = true;
            if (!consume(operand)) arg = initial;
        }
    }
    return !path || paths(directories);
}

bool Shell::Completion::paths(bool directories) noexcept {
    // Retain the opening quote in arg to replace the entire original token.
    auto path = arg;
    const bool quote = !path.empty() && path.front() == '"';
    if (quote) path.remove_prefix(1);
    const bool raw_spaces = !quote && path.find(' ') != path.npos;
    if (path.find('"') != path.npos || (raw_spaces && shell.cursor_ != shell.length_)) return false;
    const auto slash = path.rfind('/');
    const auto directory = slash == path.npos ? std::string_view{} : path.substr(0, slash + 1);
    const auto prefix = slash == path.npos ? path : path.substr(slash + 1);
    Card::Path parent;
    Card::Info info;
    if (shell.card_.locate(shell.cwd_, directory.empty() ? "." : directory, parent, info) != Card::Error::none)
        return false;
    struct Search {
        Completion &choices;
        std::string_view directory, prefix;
        bool only_directories, quote, raw_spaces;
        unsigned inspected = 0;
    } search{*this, directory, prefix, directories, quote, raw_spaces};
    const auto visit = [](void *context, std::string_view name, Card::Info entry) noexcept {
        auto &state = *static_cast<Search *>(context);
        if (++state.inspected > Shell::suggestion_scan_limit) { state.choices.scan_complete = false; return false; }
        if (name.empty() || name.size() > Card::name_limit || !starts_with(name, state.prefix) ||
            (state.only_directories && !entry.directory) ||
            (name.front() == '-' && state.directory.empty())) return true;
        for (unsigned char ch : name) if (ch < 32 || ch > 126 || ch == '"') return true;
        const bool quoted = state.quote || name == "|" || name.find(' ') != name.npos ||
                            state.directory.find(' ') != state.directory.npos;
        state.choices.add(name, state.directory, quoted, entry.directory, state.raw_spaces);
        return true;
    };
    return shell.card_.list(parent, visit, &search) == Card::Error::none;
}

bool Shell::Completion::finish() noexcept {
    if (!count) return false;
    if (count == 1 && scan_complete)
        return shell.apply_completion(shell.suggestion_begin_, shell.suggestion_end_, shell.suggestions_[0].data());
    shell.suggestion_count_ = static_cast<unsigned char>(count);
    shell.suggestion_selected_ = 0;
    shell.suggestion_more_ = overflow || !scan_complete;
    const auto prefix = typed.substr(shell.suggestion_begin_);
    if (scan_complete && shell.suggestion_end_ == shell.cursor_ && common > prefix.size() &&
        starts_with({shell.suggestions_[0].data(), common}, prefix))
        shell.suggestion_common_ = static_cast<unsigned char>(common);
    return true;
}

bool Shell::complete() noexcept {
    if (history_search_active_) return history_search(true);
    if (confirming_remove() || confirming_poweroff() || ssh_active()) return false;
    if (suggestion_count_) {
        if (suggestion_common_ && suggestion_end_ == cursor_) {
            apply_completion(suggestion_begin_, suggestion_end_,
                             {suggestions_[0].data(), suggestion_common_});
            suggestion_end_ = static_cast<unsigned char>(cursor_);
            suggestion_common_ = 0;
            return true;
        }
        return move_suggestion(true);
    }

    const std::string_view full(input(), length_), typed = full.substr(0, cursor_);
    const auto first = typed.find_first_not_of(' ');
    if (first == typed.npos) return false;
    const auto word_end = typed.find(' ', first);
    const auto *item = word_end == typed.npos ? nullptr : lookup(typed.substr(first, word_end - first));
    std::size_t stage = first;
    std::size_t pipe;
    if (!find_pipe(typed, pipe)) return false;
    const bool filter = pipe != typed.npos;
    if (filter) {
        if (!item || item->name != "cat" || pipe <= word_end) return false;
        auto left = typed.substr(word_end, pipe - word_end);
        std::string_view source;
        if (!take_argument(left, source) || !left.empty()) return false;
        stage = typed.find_first_not_of(' ', pipe + 1);
        if (stage == typed.npos) stage = typed.size();
    }

    const auto end_of_word = typed.find(' ', stage);
    const auto active_word = end_of_word == typed.npos ? std::string_view{} : typed.substr(stage, end_of_word - stage);
    const auto *active = lookup(active_word);
    if (!active && !filter) if (const auto *name = local_alias(active_word)) active = lookup(name);
    if (end_of_word != typed.npos && (!active || (filter && !pipe_filter(*active)))) return false;
    auto args_start = end_of_word == typed.npos ? stage : typed.find_first_not_of(' ', end_of_word);
    if (args_start == typed.npos) args_start = typed.size();
    Completion choices{*this, full, typed, typed.substr(args_start)};
    if (!active || active->name == "help") {
        const bool spanish = filter ? typed.substr(first, word_end - first) == item->spanish :
            active && typed.substr(stage, end_of_word - stage) == active->spanish;
        choices.catalogue(filter, spanish);
    } else if (!choices.arguments(active->operation(), filter)) {
        return false;
    }
    return choices.finish();
}

void Shell::storage_lost() noexcept {
    cwd_ = Card::Path{'/'};
    page_path_ = {};
    modal_path_ = {};
    show(ShellOutput::error);
    print("SD no disponible. Ruta: /");
}

void Shell::reset() noexcept {
    // Reconstruct in place: do not put another entire scrollback ring on the embedded stack.
    const auto card = card_;
    auto *system = system_;
    auto *network = network_;
    auto *ssh = ssh_;
    auto *history_store = history_store_;
    const bool history_enabled = history_enabled_;
    this->~Shell();
    ::new (this) Shell{card, system, network, ssh, history_store};
    history_enabled_ = history_enabled;
}

int Shell::scrollback_first(ReadingFont font) const noexcept {
    const auto end = scrollback_end();
    return std::max(0, end - output_rows(font));
}

const Shell::VisualLine* Shell::scrollback_line(int index) const noexcept {
    if (index < 0 || index >= scroll_count_) return nullptr;
    return &scrollback_[(scroll_next_ + scrollback_limit - scroll_count_ + index) % scrollback_limit];
}

bool Shell::scroll_output(bool older, ReadingFont font) noexcept {
    if (!scroll_count_ || confirming_remove() || confirming_poweroff() || ssh_active()) return false;
    const auto before = scroll_offset_;
    if (older) {
        const int max_offset = std::max(1, scroll_count_ - output_rows(font) + 1);
        scroll_offset_ = static_cast<unsigned char>(std::min(max_offset, before + 1));
    } else if (before) {
        --scroll_offset_;
    }
    return before != scroll_offset_;
}

bool Shell::follow_output() noexcept {
    if (!scroll_offset_) return false;
    scroll_offset_ = 0;
    return true;
}

void Shell::record_line(std::string_view text, HistoryInk ink) noexcept {
    auto &entry = scrollback_[scroll_next_];
    const auto count = text.copy(entry.value.data(), columns);
    entry.value[count] = 0;
    entry.ink = ink;
    scroll_next_ = static_cast<unsigned char>((scroll_next_ + 1) % scrollback_limit);
    if (scroll_count_ < scrollback_limit) ++scroll_count_;
}

void Shell::archive_command(std::string_view command) noexcept {
    std::array<char, columns + 1> line{'b','s','>',' '};
    const auto count = command.copy(line.data() + 4, columns - 4);
    record_line({line.data(), count + 4}, HistoryInk::command);
    command.remove_prefix(count);
    if (!command.empty()) record_line(command, HistoryInk::command);
}

void Shell::archive_output() noexcept {
    if (output_ == ShellOutput::welcome || output_ == ShellOutput::cleared) return;
    if (history_enabled_ && *submitted() && !recorded_command_) {
        archive_command(submitted());
        recorded_command_ = true;
    }
    if (output_ == ShellOutput::unknown) {
        record_line("Comando desconocido.", HistoryInk::error);
        return;
    }
    // Keep interior blank lines and real results, not the live Enter/Esc page prompt.
    int end = paging_ || interface_page_ || searching() || utility_pending() ? rows - 1 : rows;
    while (end && !lines_[end - 1].value[0]) --end;
    const auto ink = output_ == ShellOutput::error ? HistoryInk::error : HistoryInk::output;
    for (int i = 0; i < end; ++i) record_line(lines_[i].value.data(), ink);
}

void Shell::show(ShellOutput output) noexcept {
    close_palette();
    cancel_history_search();
    dismiss_suggestions();
    if (output == ShellOutput::help || output == ShellOutput::commands) archive_output();
    follow_output();
    paging_ = power_pending_ = reboot_pending_ = ping_pending_ = interface_page_ = false;
    tools_.cancel();
    sleeping_ = utility_more_ = false;
    search_.cancel();
    if (confirming_create()) card_.disarm_safe_write();
    remove_path_ = {};
    submitted_ = {};
    recorded_command_ = false;
    lines_ = {};
    output_ = output;
    if (catalogue()) show_catalogue(0);
}

void Shell::reset_input_and_output() noexcept {
    input_ = {};
    length_ = cursor_ = first_visible_ = offset_ = 0;
    show(ShellOutput::cleared);
}

void Shell::clear() noexcept {
    // Wipe only the visual transcript; recall belongs to independent command history.
    scroll_next_ = scroll_count_ = scroll_offset_ = 0;
    reset_input_and_output();
}

bool Shell::recall(bool older) noexcept {
    if (history_search_active_) return history_search(older);
    if (!history_enabled_) return false;
    dismiss_suggestions();
    if (confirming_remove() || confirming_poweroff()) return false;
    if (older ? offset_ == count_ : offset_ == 0) return false;
    if (!offset_) { draft_ = input_; draft_cursor_ = cursor_; }
    offset_ += older ? 1 : -1;
    input_ = offset_ ? history_at(offset_) : draft_;
    length_ = static_cast<int>(std::strlen(input()));
    cursor_ = offset_ ? length_ : draft_cursor_;
    follow_cursor();
    return true;
}

Shell::Result Shell::submit() noexcept {
    if (palette_active()) return accept_palette() ? Result::redraw : Result::unchanged;
    if (accept_history_search()) return Result::redraw;
    if (accept_suggestion()) return Result::redraw;
    if (follow_output() && !length_) return Result::redraw;
    if (!length_) {
        if (utility_more_) { next_utility_page(); return Result::redraw; }
        if (utility_pending()) return Result::unchanged;
        if (searching()) { if (!search_.counting()) archive_output(); search_page(); return Result::redraw; }
        if (interface_page_) { archive_output(); show_interfaces(interface_offset_); return Result::redraw; }
        if (!paging_) return Result::unchanged;
        archive_output();
        if (catalogue()) show_catalogue(next_offset_);
        else if (hex_page_) show_hex(page_path_, next_offset_);
        else show_file(page_path_, next_offset_, rows - 1, true);
        return Result::redraw;
    }
    std::string_view command(input(), length_);
    while (!command.empty() && command.front() == ' ') command.remove_prefix(1);
    while (!command.empty() && command.back() == ' ') command.remove_suffix(1);
    if (confirming_remove()) {
        const auto target = remove_path_;
        const bool confirmed = command == "si";
        const auto operation = pending_write_;
        if (confirmed) {
            const auto result = confirming_create() ? card_.confirm_new_write(operation,target)
                                                     : card_.write(operation, cwd_, target.data());
            cancel_remove();
            lines_ = {};
            if (result != Card::Error::none) fail(result);
            else print(operation==Card::Write::mkdir ? "Directorio creado" :
                       operation==Card::Write::touch ? "Archivo creado" :
                       operation==Card::Write::remove_dir ? "Carpeta borrada" : "Archivo borrado");
        } else cancel_remove();
        return Result::redraw;
    }
    if (confirming_poweroff()) {
        const bool confirmed = command == "si";
        const bool reboot = reboot_pending_;
        cancel_poweroff();
        if (!confirmed) return Result::redraw;
        if (!reboot) return Result::power_off;
        if (system_ && system_->reboot) {
            lines_ = {};
            print("Reinicio solicitado");
            system_->reboot();
        }
        return Result::redraw;
    }
    const auto word = command.substr(0, command.find(' '));
    const auto *item = lookup(word);
    const auto *alias = item ? nullptr : local_alias(word);
    auto verb = item ? item->operation() : alias ? std::string_view(alias) : std::string_view{};
    auto args = command.substr(word.size());
    if (verb == "exit" && args.empty()) return Result::exit;
    if (verb == "lock" && args.empty()) return Result::lock;
    if (verb == "open" && args == " archivos") {
        archive_output();
        if (history_enabled_) archive_command(command);
        input_ = {};
        length_ = cursor_ = first_visible_ = offset_ = 0;
        if (system_ && !system_->document_admission().allowed) {
            show(ShellOutput::error);
            print(requirement_note(system_->document_admission()));
            return Result::redraw;
        }
        show(ShellOutput::cleared);
        return Result::open_files;
    }
    modal_path_ = {};
    bool open_monitor = false, open_viewer = false, open_net_diag = false;
    if (!command.empty()) {
        archive_output();
        recorded_command_ = false;
        std::string_view source;
        std::size_t split = command.npos;
        const bool valid_pipe = (!alias || (find_pipe(command, split) && split == command.npos)) &&
                                parse_pipe(command, verb, args, source);
        const bool redacted = private_arguments(verb, command);
        const bool control = verb == "history" && !args.empty();
        if ((item || alias) && valid_pipe && !redacted && !control) {
            remember(input());
            if (!alias) record_persistent(input());
        }
        if (redacted) {
            submitted_.fill(0);
            const auto label = item ? word : std::string_view{"comando"};
            std::snprintf(submitted_.data(), submitted_.size(), "%.*s [privado]",
                          static_cast<int>(label.size()), label.data());
        } else {
            submitted_ = input_;
        }
        lines_ = {};
        paging_ = ping_pending_ = interface_page_ = false;
        search_.cancel();
        tools_.cancel();
        sleeping_ = utility_more_ = false;
        if (valid_pipe) {
            open_monitor = verb == "monitor" && args.empty();
            open_net_diag = source.empty() && ((verb == "net" && args == " diag") ||
                           (verb == "ifconfig" && item && word == "red" && args == " diagnostico"));
            if (open_net_diag) show(ShellOutput::cleared);
            else execute(verb, args, source);
            open_viewer = verb == "less" && modal_path_[0];
        }
        else {
            card_.disarm_safe_write(); // malformed pipeline invalidates a prior physical grant
            output_ = ShellOutput::error;
            print("Usa cat ruta | grep ... o wc -l");
        }
    }
    input_ = {};
    length_ = cursor_ = first_visible_ = offset_ = 0;
    if (open_monitor) return Result::open_monitor;
    if (open_net_diag) return Result::open_net_diag;
    if (open_viewer) return Result::open_viewer;
    return modal_path_[0] ? Result::open_editor : Result::redraw;
}

bool Shell::poll_ssh() noexcept {
    if (!ssh_active_) return false;
    const auto state = ssh_->poll();
    if (state == SshState::running) return false;
    ssh_active_ = false;
    lines_ = {};
    if (state == SshState::closed) {
        output_ = ShellOutput::text;
        print("SSH cerrado. Terminal local.");
    } else {
        output_ = ShellOutput::error;
        print("SSH termino con error");
    }
    return true;
}

void Shell::cancel_ssh() noexcept {
    if (!ssh_active_) return;
    ssh_->cancel();
    ssh_active_ = false;
    lines_ = {};
    output_ = ShellOutput::text;
    print("SSH cancelado. Terminal local.");
}

bool Shell::poll_network() noexcept {
    if (!ping_pending_ || !network_) return false;
    const auto reply = network_->poll_ping();
    if (reply.status == PingStatus::pending) return false;
    ping_pending_ = false;
    lines_[2] = {};
    if (reply.status == PingStatus::reply) {
        ++ping_received_;
        std::snprintf(lines_[1].value.data(), columns + 1, "Respuesta: %u ms", static_cast<unsigned>(reply.ms));
    } else {
        lines_[1] = reply.status == PingStatus::timeout ? Line{"Sin respuesta"} : Line{"Destino no alcanzable"};
    }
    const unsigned lost = (ping_sent_ - ping_received_) * 100u / ping_sent_;
    char summary[sizeof("255 env / 255 rec / 4294967295% perdidos")];
    std::snprintf(summary, sizeof(summary), "%u env / %u rec / %u%% perdidos",
                  unsigned(ping_sent_), unsigned(ping_received_), lost);
    auto &line = lines_[3].value;
    const auto length = std::string_view(summary).copy(line.data(), columns);
    line[length] = 0;
    if (ping_sent_ < ping_count_) {
        if (network_->start_ping(ping_target_, ping_timeout_) == PingStart::started) {
            ++ping_sent_;
            ping_pending_ = true;
            lines_[2] = {"ESC: cancelar"};
            return true;
        }
        lines_[2] = {"No se pudo continuar"};
        output_ = ShellOutput::error;
    } else if (!ping_received_) {
        output_ = ShellOutput::error;
    }
    return true;
}

void Shell::show_interfaces(std::size_t offset) noexcept {
    lines_ = {};
    interface_page_ = false;
    output_ = ShellOutput::text;
    print(network_->label());
    struct List {
        Shell &shell;
        std::size_t skip;
        int row = 1;
    } list{*this, offset};
    const auto visit = [](void *context, const NetworkInterface &entry) noexcept {
        auto &list = *static_cast<List *>(context);
        if (list.skip) { --list.skip; return true; }
        if (list.row == rows - 1) {
            list.shell.interface_page_ = true;
            return false;
        }
        auto &line = list.shell.lines_[list.row++];
        const auto ip = entry.info.address;
        if (entry.has_ipv4) {
            std::snprintf(line.value.data(), columns + 1, "if%u %s %u.%u.%u.%u",
                          unsigned(entry.index), entry.active ? "UP" : "DOWN",
                          unsigned(ip[0]), unsigned(ip[1]), unsigned(ip[2]), unsigned(ip[3]));
        } else {
            std::snprintf(line.value.data(), columns + 1, "if%u %s sin IPv4",
                          unsigned(entry.index), entry.active ? "UP" : "DOWN");
        }
        return true;
    };
    if (!network_->interfaces(visit, &list)) {
        lines_ = {};
        interface_page_ = false;
        output_ = ShellOutput::error;
        return print("No se pudieron leer interfaces");
    }
    if (list.row == 1) lines_[1] = {"Sin interfaces disponibles"};
    if (interface_page_) {
        interface_offset_ = offset + rows - 2;
        lines_.back() = {"Enter: mas  ESC: cancelar"};
    }
}

void Shell::cancel_ping() noexcept {
    archive_output();
    reset_input_and_output();
    output_ = ShellOutput::text;
    print("Ping cancelado");
}

void Shell::cancel_page() noexcept {
    archive_output();
    reset_input_and_output();
    output_ = ShellOutput::text;
    print("Lectura cancelada");
}

void Shell::cancel_remove() noexcept {
    const bool creating = pending_write_==Card::Write::mkdir || pending_write_==Card::Write::touch;
    if (creating) card_.disarm_safe_write();
    remove_path_ = {};
    input_ = {};
    length_ = cursor_ = first_visible_ = offset_ = 0;
    lines_ = {};
    output_ = ShellOutput::text;
    print(creating ? "Creacion cancelada" : "Borrado cancelado");
}

void Shell::cancel_poweroff() noexcept {
    const bool reboot = reboot_pending_;
    archive_output();
    reset_input_and_output();
    output_ = ShellOutput::text;
    print(reboot ? "Reinicio cancelado" : "Apagado cancelado");
}

void Shell::print(std::string_view text) noexcept {
    for (auto &line : lines_) {
        if (text.empty()) return;
        const auto n = std::min({text.size(), text.find('\n'), std::size_t(columns)});
        text.copy(line.value.data(), n);
        text.remove_prefix(n);
        if (!text.empty() && text.front() == '\n') text.remove_prefix(1);
    }
    if (!text.empty()) lines_.back() = {"... Salida truncada"};
}

void Shell::fail(Card::Error error) noexcept {
    lines_ = {};
    paging_ = false;
    search_.cancel();
    output_ = ShellOutput::error;
    print(message(error));
}

void Shell::show_file(const Card::Path &path, std::uint64_t offset, int limit, bool paginate) noexcept {
    lines_ = {};
    output_ = ShellOutput::text;
    paging_ = hex_page_ = false;
    Card::Path resolved;
    Card::Info info;
    const auto status = card_.locate(cwd_, path.data(), resolved, info);
    if (status != Card::Error::none) return fail(status);
    if (info.directory) return fail(Card::Error::is_directory);
    if (offset >= info.bytes) {
        print(info.bytes ? "Fin del archivo" : "Archivo vacio");
        return;
    }
    const auto cutoff = offset + std::min<std::uint64_t>(512, info.bytes - offset);
    std::array<char, 96> block{};
    int line = 0, col = 0;
    while (line < limit && offset < cutoff) {
        std::size_t size = 0;
        const auto amount = static_cast<std::size_t>(std::min<std::uint64_t>(block.size(), cutoff - offset));
        const auto status = card_.read_block(resolved, offset, block.data(), amount, size);
        if (status != Card::Error::none) return fail(status);
        if (!size) return fail(Card::Error::io);
        for (std::size_t i = 0; i < size && line < limit;) {
            const auto ch = static_cast<unsigned char>(block[i]);
            if (ch == '\n') { ++line; col = 0; }
            else if (ch != '\r') {
                const char cell = card_preview::cell(ch);
                if (!cell) return fail(Card::Error::binary);
                if (col == columns) {
                    ++line;
                    col = 0;
                    if (line == limit) break;
                }
                lines_[line].value[col++] = cell;
            }
            ++i;
            ++offset;
        }
    }
    if (offset < info.bytes) {
        if (paginate) {
            paging_ = true;
            page_path_ = resolved;
            next_offset_ = offset;
            lines_.back() = {"Enter: mas  ESC: cancelar"};
        } else if (limit == rows) {
            lines_.back() = {"... Salida truncada"};
        } else {
            lines_.back() = {"... Usa more para seguir"};
        }
    } else if (paginate) {
        lines_.back() = {"Fin del archivo"};
    }
}

void Shell::show_hex(const Card::Path &path, std::uint64_t offset) noexcept {
    lines_ = {};
    output_ = ShellOutput::text;
    paging_ = hex_page_ = false;
    Card::Path resolved;
    Card::Info info;
    const auto status = card_.locate(cwd_, path.data(), resolved, info);
    if (status != Card::Error::none) return fail(status);
    if (info.directory) return fail(Card::Error::is_directory);
    if (offset >= info.bytes) return print(info.bytes ? "Fin del archivo" : "Archivo vacio");

    constexpr std::size_t per_line = 4;
    constexpr char digits[] = "0123456789ABCDEF";
    static_assert(17 + 3 * per_line + per_line <= columns);
    std::array<char, per_line * (rows - 1)> block{};
    const auto amount = static_cast<std::size_t>(std::min<std::uint64_t>(block.size(), info.bytes - offset));
    const auto error = card_preview::read_exact(card_, resolved, offset, block.data(), amount);
    if (error != Card::Error::none) return fail(error);

    for (std::size_t start = 0; start < amount; start += per_line) {
        auto &line = lines_[start / per_line].value;
        const auto address = offset + start;
        for (int i = 0; i < 16; ++i) line[i] = digits[(address >> (60 - 4 * i)) & 15];
        const auto count = std::min(per_line, amount - start);
        std::fill_n(line.begin() + 16, 1 + 3 * per_line, ' ');
        for (std::size_t i = 0; i < count; ++i) {
            const auto byte = static_cast<unsigned char>(block[start + i]);
            line[17 + 3 * i] = digits[byte >> 4];
            line[18 + 3 * i] = digits[byte & 15];
            line[17 + 3 * per_line + i] = byte >= 32 && byte < 127 ? static_cast<char>(byte) : '.';
        }
    }
    next_offset_ = offset + amount;
    paging_ = hex_page_ = next_offset_ < info.bytes;
    page_path_ = resolved;
    lines_.back() = paging_ ? Line{"Enter: mas  ESC: cancelar"} : Line{"Fin del archivo"};
}

void Shell::tail_file(const Card::Path &path, std::uint64_t size) noexcept {
    lines_ = {};
    output_ = ShellOutput::text;
    if (!size) return print("Archivo vacio");
    constexpr std::uint64_t scan_limit = 4096;
    const auto floor = size > scan_limit ? size - scan_limit : 0;
    auto end = size;
    std::array<char, 96> block{};
    std::array<char, columns> suffix{};
    std::size_t length = 0;
    int count = 0;
    bool clipped = false;
    const auto emit = [&] {
        auto &line = lines_[rows - 1 - count++].value;
        std::reverse_copy(suffix.begin(), suffix.begin() + length, line.begin());
        if (clipped) std::copy_n("...", 3, line.begin());
        length = 0;
        clipped = false;
    };
    while (end > floor && count < rows) {
        const auto request = static_cast<std::size_t>(std::min<std::uint64_t>(block.size(), end - floor));
        const auto offset = end - request;
        std::size_t got = 0;
        const auto result = card_.read_block(path, offset, block.data(), request, got);
        if (result != Card::Error::none) return fail(result);
        if (got != request) return fail(Card::Error::io);
        for (auto i = got; i > 0 && count < rows;) {
            const auto ch = static_cast<unsigned char>(block[--i]);
            if (ch == '\n') {
                if (offset + i + 1 != size) emit();
            } else if (ch != '\r') {
                const char cell = card_preview::cell(ch);
                if (!cell) return fail(Card::Error::binary);
                if (length == suffix.size()) clipped = true;
                else suffix[length++] = cell;
            }
        }
        end = offset;
    }
    if (count < rows) {
        if (floor && length >= 3) clipped = true;
        emit();
    }
    const int first = rows - count;
    if (first) {
        for (int i = 0; i < count; ++i) lines_[i] = lines_[first + i];
        for (int i = count; i < rows; ++i) lines_[i] = {};
    }
    if (floor && count < rows) lines_[count] = {"Cola limitada a 4 KiB"};
}

void Shell::cancel_search() noexcept {
    archive_output();
    search_.cancel();
    follow_output();
    lines_ = {};
    output_ = ShellOutput::text;
    print("Busqueda cancelada");
}

bool Shell::poll_text() noexcept {
    if (!search_.counting()) return false;
    search_page();
    return !search_.counting();
}

void Shell::search_page() noexcept {
    static_assert(ShellSearch::rows + 1 == rows && ShellSearch::columns == columns);
    ShellSearch::Page page;
    const bool count_only = search_.counting(), preview = search_.text_preview();
    const auto error = search_.advance(card_, page);
    if (error != Card::Error::none) return fail(error);
    lines_ = {};
    output_ = ShellOutput::text;
    for (int i = 0; i < ShellSearch::rows; ++i) lines_[i].value = page[i];
    if (searching()) lines_.back() = count_only ? Line{"Contando...  ESC: cancelar"} :
                                                         Line{"Enter: seguir  ESC: cancelar"};
    else if (search_.tail_limited()) lines_.back() = {"Cola limitada a 4 KiB"};
    else if (preview) lines_.back() = {"Fin de la vista"};
    else if (!count_only)
        lines_.back() = search_.matched() ? Line{"Fin de la busqueda"} : Line{"Sin coincidencias"};
}

void Shell::show_catalogue(std::size_t first) noexcept {
    lines_ = {};
    int row = 0;
    while (row < rows - 1 && first < std::size(commands))
        pair_line(lines_[row++], commands[first++]);
    next_offset_ = first;
    paging_ = first < std::size(commands);
    lines_.back() = paging_ ? Line{"Enter: mas  Esc: cancelar"} : Line{"help/ayuda comando  Tab: completar"};
}



const Appearance& Shell::appearance() const noexcept {
    static constexpr Appearance fallback{};
    return system_ ? system_->appearance : fallback;
}

const char* Shell::local_alias(std::string_view name) const noexcept {
    for (const auto &slot : aliases_) if (slot.target && name == slot.name.data()) return slot.target;
    return nullptr;
}

const char* Shell::local_value(std::string_view name) const noexcept {
    if (name.empty()) return nullptr;
    for (const auto &slot : variables_) if (name == slot.name.data()) return slot.value.data();
    return nullptr;
}

bool Shell::local_command(std::string_view verb, std::string_view args) noexcept {
    if (verb != "alias" && verb != "unalias" && verb != "set" && verb != "unset") return false;
    const auto fail_usage = [&](const char *why) {
        output_ = ShellOutput::error;
        print(why);
        return true;
    };
    if (verb == "alias" && args.empty()) {
        unsigned row = 0;
        constexpr int name_width = static_cast<int>(local_name);
        constexpr int target_width = columns - name_width - 4;
        static_assert(target_width > 0);
        for (const auto &slot : aliases_) if (slot.target)
            std::snprintf(lines_[row++].value.data(), columns+1, "%.*s -> %.*s",
                          name_width, slot.name.data(), target_width, slot.target);
        if (!row) print("Sin alias locales");
        return true;
    }
    std::string_view name, value;
    if (!take_argument(args, name) || name.size() > local_name ||
        name.front() < 'a' || name.front() > 'z' ||
        std::any_of(name.begin(), name.end(), [](char c) {
            return !((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_');
        }) || lookup(name) || name == "si" || name == "no" || name == "yes") {
        return fail_usage("Nombre reservado o no valido");
    }
    const bool removing = verb == "unalias" || verb == "unset";
    if ((!removing && !take_argument(args, value, true)) || !args.empty())
        return fail_usage("Usa nombre y un valor literal");
    if (verb == "alias" || verb == "unalias") {
        AliasSlot *empty = nullptr, *found = nullptr;
        for (auto &slot : aliases_) {
            if (slot.target && name == slot.name.data()) found = &slot;
            if (!slot.target && !empty) empty = &slot;
        }
        if (removing) {
            if (!found) return fail_usage("Alias no encontrado");
            *found = {};
            print("Alias quitado");
            return true;
        }
        if (local_value(name)) return fail_usage("Nombre de variable reservado");
        const auto *built_in = lookup(value);
        static constexpr std::string_view allowed[] = {
            "pwd", "ls", "cat", "head", "tail", "more", "hex", "df", "tree", "stat", "du",
            "checksum", "integrity", "sysinfo", "version", "date", "uptime", "calc", "peren", "gofio", "chacho"
        };
        if (!built_in || std::find(std::begin(allowed), std::end(allowed), built_in->operation()) == std::end(allowed))
            return fail_usage("Alias solo a comando de lectura");
        if (!found) found = empty;
        if (!found) return fail_usage("Limite: 6 alias");
        *found = {};
        name.copy(found->name.data(), name.size());
        found->target = built_in->operation().data();
        print("Alias local guardado");
        return true;
    }
    VarSlot *empty = nullptr, *found = nullptr;
    for (auto &slot : variables_) {
        if (name == slot.name.data()) found = &slot;
        if (!slot.name[0] && !empty) empty = &slot;
    }
    if (removing) {
        if (!found) return fail_usage("Variable no encontrada");
        *found = {};
        print("Variable quitada");
        return true;
    }
    if (local_alias(name)) return fail_usage("Nombre de alias reservado");
    if (value.size() > local_value_limit) return fail_usage("Variable: maximo 24 B");
    if (!found) found = empty;
    if (!found) return fail_usage("Limite: 4 variables");
    *found = {};
    name.copy(found->name.data(), name.size());
    value.copy(found->value.data(), value.size());
    print("Variable local guardada");
    return true;
}

bool Shell::theme_command(std::string_view args) noexcept {
    const auto error = [&](const char *why) {
        output_ = ShellOutput::error;
        print(why);
        return true;
    };
    if (!system_) return error("Apariencia no disponible");
    auto &profile = system_->appearance;
    if (args.empty()) {
        std::snprintf(lines_[0].value.data(), columns + 1, "Tema: %s", theme_names[static_cast<unsigned>(profile.theme)].data());
        lines_[1] = {"basalto  teide  aliseo"};
        lines_[2] = {"laurisilva  tajinaste  ceniza"};
        lines_[3] = {"color ROL TEMA / arte FIGURA"};
        lines_[4] = {"guardar / cargar / borrar"};
        lines_[5] = {"restaurar: Basalto de fabrica"};
        return true;
    }
    std::string_view action, key, value;
    if (!take_argument(args, action)) return error("Opcion de tema no valida");
    if (action == "color") {
        if (!take_argument(args, key) || !take_argument(args, value) || !args.empty())
            return error("Usa color ROL TEMA");
        auto role = std::find(std::begin(tone_names), std::end(tone_names), key);
        if (role == std::end(tone_names))
            return error("Roles: prompt texto resultado\nerror ascii");
        const auto it = std::find(std::begin(theme_names), std::end(theme_names), value);
        if (it == std::end(theme_names) && value != "base") return error("Tema no valido");
        profile.roles[role - std::begin(tone_names)] =
            value == "base" ? Appearance::inherit : static_cast<std::uint8_t>(it - std::begin(theme_names));
        print("Color aplicado");
        return true;
    }
    if (action == "arte") {
        if (!take_argument(args, value) || !args.empty()) return error("Usa arte teide o peren");
        if (value == "teide") profile.welcome = WelcomeChoice::teide;
        else if (value == "peren") profile.welcome = WelcomeChoice::peren;
        else return error("Usa arte teide o peren");
        show(ShellOutput::welcome);
        return true;
    }
    if (!args.empty()) return error("Opcion de tema no valida");
    if (action == "restaurar") { profile = {}; print("Basalto de fabrica"); return true; }
    if (action == "guardar" || action == "cargar" || action == "borrar") {
        auto *store = system_->theme_store;
        if (!store) return error("Preferencias no disponibles");
        if (action == "guardar") {
            if (!store->write(ThemeStore::encode(profile))) return error("Error al guardar preferencias");
            print("Preferencias guardadas");
        } else if (action == "borrar") {
            if (!store->erase()) return error("Error al borrar preferencias");
            print("Preferencias guardadas borradas");
        } else {
            ThemeStore::Record data{};
            const auto outcome = store->read(data);
            if (outcome == ThemeStore::Read::missing) return error("No hay preferencias guardadas");
            if (outcome == ThemeStore::Read::io) return error("Error al cargar preferencias");
            if (outcome != ThemeStore::Read::ready || !ThemeStore::decode(data, profile))
                return error("Preferencias no validas");
            print("Preferencias aplicadas");
        }
        return true;
    }
    const auto it = std::find(std::begin(theme_names), std::end(theme_names), action);
    if (it == std::end(theme_names)) return error("Tema no valido");
    profile.theme = static_cast<Theme>(it - std::begin(theme_names));
    profile.roles.fill(Appearance::inherit);
    print("Tema aplicado");
    return true;
}

bool Shell::execute_identity(std::string_view verb, std::string_view args) noexcept {
    if (local_command(verb, args)) return true;
    if (verb == "tajinaste") return theme_command(args);
    if (verb == "echo") {
        // Only a whole, unquoted value expands, after command and pipe parsing.
        // The returned bytes go straight to the display and never to execution.
        while (!args.empty() && args.front() == ' ') args.remove_prefix(1);
        if (args.empty() || args.front() != '$' || args.find(' ') != args.npos) return false;
        if (const auto *value = local_value(args.substr(1))) print(value);
        else { output_ = ShellOutput::error; print("Variable no encontrada"); }
        return true;
    }
    if (verb != "peren" && verb != "magma" && verb != "chacho" && verb != "gofio") return false;
    if (!args.empty()) {
        output_ = ShellOutput::error;
        print("Este comando no usa argumentos");
        return true;
    }
    if (verb == "peren") { output_ = ShellOutput::mascot; return true; }
    if (verb == "chacho") { print("Chacho, que bueno verte."); return true; }
    if (verb == "gofio") { print("Gofio: combustible de Peren."); return true; }
    int tenths = 0;
    if (system_ && system_->temperature_tenths && system_->temperature_tenths(tenths)) {
        const auto signed_value = static_cast<long long>(tenths);
        const auto mag = static_cast<unsigned long long>(signed_value < 0 ? -signed_value : signed_value);
        std::snprintf(lines_[0].value.data(), columns + 1, "Interna: %s%llu.%u C",
                      signed_value < 0 ? "-" : "", mag / 10, static_cast<unsigned>(mag % 10));
    } else print("Temperatura no disponible");
    return true;
}

bool Shell::execute_utility(std::string_view verb, std::string_view args) noexcept {
    const auto error = [&](std::string_view msg) noexcept {
        output_ = ShellOutput::error;
        print(msg);
        return true;
    };
    if (verb == "echo") {
        while (!args.empty() && args.front() == ' ') args.remove_prefix(1);
        if (!args.empty() && args.front() == '"') {
            std::string_view text;
            if (args == "\"\"") args = {};
            else if (!take_argument(args, text, true) || !args.empty())
                return error("Usa echo \"texto\" o texto libre");
            else args = text;
        } else if (args.find('"') != args.npos) {
            return error("Comillas no validas");
        }
        print(args);
        return true;
    }
    if (verb == "calc") {
        std::int64_t result = 0;
        switch (calculate(args, result)) {
        case CalcError::zero: return error("Division por cero");
        case CalcError::overflow: return error("Entero fuera de rango");
        case CalcError::too_deep: return error("Maximo 8 parentesis anidados");
        case CalcError::syntax: return error("Expresion no valida");
        case CalcError::none: break;
        }
        std::snprintf(lines_[0].value.data(), columns + 1, "%lld", static_cast<long long>(result));
        return true;
    }
    if (verb == "date" && (!args.empty() || (system_ && system_->clock()))) {
        while (!args.empty() && args.front() == ' ') args.remove_prefix(1);
        auto *clock = system_ ? system_->clock() : nullptr;
        if (!clock || !system_->monotonic_ms) return error("Reloj no disponible");
        const auto now = system_->monotonic_ms();
        if (args.substr(0,5) == "zone ") {
            if (!clock->set_zone(args.substr(5))) return error("Zona: utc, canarias, madrid");
        } else if (args.substr(0,4) == "set ") {
            if (args.size()!=31 || args.substr(23)!=" confirm")
                return error("date set YYYY-MM-DD HH:MM:SS\nUTC; termina con confirm");
            if (!clock->set_utc(args.substr(4,19),now)) return error("Fecha UTC no valida (2000-2099)");
        } else if (args=="clear confirm") {
            clock->clear();
        } else if (!args.empty() && args!="status") {
            return error("date | date zone zona\ndate set fecha hora confirm\ndate clear confirm");
        }
        const auto reading=clock->reading(now);
        const auto *shown=clock->display(now);
        std::array<char,20> utc{};
        if (!reading.available() || !shown || !SystemClock::format_utc(reading.utc,utc)) {
            print("Fecha no disponible");
        } else {
            std::snprintf(lines_[0].value.data(),columns+1,"%s UTC",utc.data());
            std::snprintf(lines_[1].value.data(),columns+1,"%s %s",shown->date.data(),shown->time.data());
        }
        std::snprintf(lines_[2].value.data(),columns+1,"Zona: %s",clock->zone_name());
        lines_[3] = reading.source==ClockSource::manual ? Line{"Fuente: ajuste manual"} :
                    reading.source==ClockSource::host ? Line{"Fuente: reloj del anfitrion"} : Line{"Fuente: sin hora"};
        lines_[4] = {"TLS: tiempo no verificado"};
        return true;
    }
    if (verb == "date" || verb == "uptime" || verb == "reboot" || verb == "version") {
        if (!args.empty()) return error("Este comando no usa argumentos");
        if (verb == "version") {
            const auto v = system_ && system_->firmware_version ? system_->firmware_version()
                                                                : system_identity().version;
            print("Basalt OS");
            const auto n = v.copy(lines_[1].value.data(), columns);
            if (n < v.size()) lines_[1].value[n - 1] = '~';
            return true;
        }
        if (verb == "reboot") {
            if (!system_ || !system_->reboot) return error("Reinicio no disponible");
            reboot_pending_ = true;
            print("Reiniciar Basalt OS?\nEscribe si y pulsa Enter\nESC: cancelar");
            return true;
        }
        if (verb == "uptime") {
            if (!system_ || !system_->monotonic_ms) return error("Actividad no disponible");
            const auto total = system_->monotonic_ms() / 1000;
            std::snprintf(lines_[0].value.data(), columns + 1, "%llu d %02u:%02u:%02u",
                          static_cast<unsigned long long>(total / 86400),
                          unsigned(total / 3600 % 24), unsigned(total / 60 % 60), unsigned(total % 60));
            lines_[1] = system_->simulated ? Line{"Fuente: arranque del anfitrion"}
                                           : Line{"Fuente: arranque del dispositivo"};
            return true;
        }
        if (!system_ || system_->clock_service_registered || !system_->utc_seconds) return error("Fecha no disponible");
        const auto seconds = system_->utc_seconds();
        if (seconds <= 0 || seconds > 253402300799LL) return error("Fecha no disponible");
        const auto time = static_cast<std::time_t>(seconds);
        if (static_cast<std::int64_t>(time) != seconds) return error("Fecha no disponible");
        const auto *const utc = std::gmtime(&time);
        if (!utc || !std::strftime(lines_[0].value.data(), columns + 1, "%Y-%m-%d %H:%M:%S UTC", utc))
            return error("Fecha no disponible");
        lines_[1] = system_->simulated ? Line{"Fuente: reloj del anfitrion"} : Line{"Fuente: reloj del dispositivo"};
        return true;
    }
    if (verb == "sleep") {
        std::string_view value;
        unsigned seconds;
        if (!take_argument(args, value) || !args.empty() || !parse_number(value, 60, seconds))
            return error("Usa sleep segundos (0-60)");
        if (!system_ || !system_->monotonic_ms) return error("Temporizador no disponible");
        sleeping_ = seconds != 0;
        sleep_start_ = system_->monotonic_ms();
        sleep_length_ = std::uint64_t(seconds) * 1000;
        if (sleeping_) lines_.back() = {"Esperando...  Esc: cancelar"};
        else print("Espera terminada");
        return true;
    }

    if (verb == "integrity" && args == " apps") {
        print("Apps internas: N/D\nIntegradas en firmware\nSin binario/ref accesible\nNo verifica autenticidad");
        if (!system_) lines_[4] = {"Modo: N/D"};
        else if (system_->simulated) lines_[4] = {"Modo: SIM"};
        else lines_[4] = {"Modo: ADV"};
        return true;
    }
    using Kind = ShellTools::Kind;
    const auto kind = verb == "tree" ? Kind::tree : verb == "du" ? Kind::du :
                      verb == "sort" ? Kind::sort : verb == "uniq" ? Kind::uniq :
                      verb == "diff" ? Kind::diff : verb == "checksum" ? Kind::checksum :
                      verb == "integrity" ? Kind::integrity : Kind::none;
    if (kind == Kind::none && verb != "stat") return false;
    if (kind == Kind::integrity && system_) {
        const auto admission = system_->document_admission();
        if (!admission.allowed) return error(requirement_note(admission));
    }
    std::string_view first, second;
    if (args.empty() && (kind == Kind::tree || kind == Kind::du)) first = ".";
    else if (!take_argument(args, first) ||
             (kind == Kind::diff && !take_argument(args, second)) ||
             (kind == Kind::integrity && !args.empty() && !take_argument(args,second)) || !args.empty()) {
        return error(kind == Kind::diff ? "Usa dos rutas de texto" :
                     kind == Kind::integrity ? "Usa integrity ruta [ref] | apps" : "Usa una ruta, sin flags");
    }
    if (verb == "stat") {
        Card::Path path;
        Card::Info info;
        const auto result = card_.locate(cwd_, first, path, info);
        if (result != Card::Error::none) { fail(result); return true; }
        print(path.data()); // a normalized path occupies up to two rows
        lines_[2] = info.directory ? Line{"Tipo: directorio"} : Line{"Tipo: archivo"};
        if (!info.directory)
            std::snprintf(lines_[3].value.data(), columns + 1, "Datos: %llu B",
                          static_cast<unsigned long long>(info.bytes));
        return true;
    }
    const auto mode = !system_ ? IntegrityJob::Mode::unknown : system_->simulated ?
        IntegrityJob::Mode::simulated : IntegrityJob::Mode::device;
    const auto result = tools_.begin(kind, card_, cwd_, first, second,mode);
    if (result != Card::Error::none) {
        if (tools_.limit_error()) return error(tools_.limit_error());
        fail(result); return true;
    }
    utility_rows_ = 0;
    lines_.back() = {"Procesando...  Esc: cancelar"};
    return true;
}

bool Shell::poll_utility() noexcept {
    if (sleeping_) {
        const auto now = system_->monotonic_ms();
        if (now < sleep_start_ || now - sleep_start_ < sleep_length_) return false;
        sleeping_ = false;
        lines_ = {};
        print("Espera terminada");
        return true;
    }
    if (!tools_.active() || utility_more_) return false;
    if (tools_.integrity_active() && system_) {
        const auto admission = system_->document_admission();
        if (!admission.allowed) {
            tools_.cancel();
            utility_more_ = false;
            lines_ = {};
            output_ = ShellOutput::error;
            print(requirement_note(admission));
            return true;
        }
    }
    static_assert(std::tuple_size_v<ShellTools::Row> == columns + 1);
    const bool integrity = tools_.integrity_active();
    const auto progress = tools_.step(card_, utility_next_);
    switch (progress) {
    case ShellTools::Step::pending: return false;
    case ShellTools::Step::row:
        if (!utility_next_[0]) utility_next_ = {"[linea vacia]"};
        if (utility_rows_ == rows - 1) {
            utility_more_ = true;
            lines_.back() = {"Enter: mas  Esc: cancelar"};
        } else {
            lines_[utility_rows_++].value = utility_next_;
        }
        return true;
    case ShellTools::Step::failed:
        if (integrity) { lines_ = {}; utility_rows_ = 0; }
        output_ = ShellOutput::error;
        lines_.back() = {};
        {
            const auto *msg = tools_.limit_error() ? tools_.limit_error() : message(tools_.error());
            std::snprintf(lines_.back().value.data(), columns + 1, "%s", msg);
        }
        return true;
    case ShellTools::Step::end:
        lines_.back() = {};
        if (!utility_rows_) lines_[0] = {"Sin resultados"};
        return true;
    }
    return false;
}

void Shell::next_utility_page() noexcept {
    archive_output();
    lines_ = {};
    lines_[0].value = utility_next_;
    lines_.back() = {"Procesando...  Esc: cancelar"};
    utility_rows_ = 1;
    utility_more_ = false;
}

void Shell::cancel_utility() noexcept {
    if (!tools_.integrity_active()) archive_output();
    const bool waiting = sleeping_;
    tools_.cancel();
    sleeping_ = utility_more_ = false;
    lines_ = {};
    output_ = ShellOutput::text;
    print(waiting ? "Espera cancelada" : "Operacion cancelada");
}

void Shell::execute(std::string_view verb, std::string_view args, std::string_view source) noexcept {
    if (verb == "clear" && args.empty()) return clear();
    if (verb == "help" && args.empty()) { output_ = ShellOutput::help; return show_catalogue(0); }
    output_ = ShellOutput::text;
    if (verb == "pwd" && args.empty()) return print(cwd());
    if ((verb == "edit" || verb == "less") && system_ && !system_->document_admission().allowed) {
        output_ = ShellOutput::error;
        return print(requirement_note(system_->document_admission()));
    }
    if (verb == "events") return show_events(args);
    if (verb == "monitor") {
        if (args.empty()) return print("Monitor de recursos");
        output_ = ShellOutput::error;
        return print("monitor no usa argumentos");
    }
    if (execute_identity(verb, args) || execute_utility(verb, args)) return;
    if (verb == "ssh") {
        auto rest = args;
        std::string_view token, destination;
        unsigned port = 22;
        bool port_given = false, valid = true;
        while (!rest.empty()) {
            if (!take_argument(rest, token, true)) { valid = false; break; }
            if (token == "-p") {
                if (port_given || !take_argument(rest, token) || !parse_number(token, 65535, port) || !port) {
                    valid = false;
                    break;
                }
                port_given = true;
            } else if (destination.empty()) destination = token;
            else { valid = false; break; }
        }
        const auto at = destination.find('@');
        const auto user = destination.substr(0, at);
        SshTarget target{};
        if (!valid || at == destination.npos || user.empty() || user.front() == '-' ||
            user.size() > SshTarget::user_limit ||
            !std::all_of(user.begin(), user.end(), [](const char ch) {
                return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                       (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' || ch == '.';
            }) || !parse_ipv4(destination.substr(at + 1), target.address) ||
            target.address[0] == 0 || target.address[0] >= 224) {
            output_ = ShellOutput::error;
            return print("Usa ssh usuario@IPv4 [-p puerto]");
        }
        user.copy(target.user.data(), user.size());
        target.port = static_cast<std::uint16_t>(port);
        if (!ssh_) {
            output_ = ShellOutput::error;
            return print("SSH no disponible en este equipo");
        }
        switch (ssh_->start(target)) {
        case SshStart::started:
            ssh_active_ = true;
            return print("SSH en consola de Windows\nexit: volver a Basalt");
        case SshStart::missing_key:
            output_ = ShellOutput::error;
            return print("Falta la clave privada de Basalt");
        case SshStart::missing_hosts:
            output_ = ShellOutput::error;
            return print("Falta la huella de confianza");
        case SshStart::error:
            output_ = ShellOutput::error;
            return print("No se pudo abrir OpenSSH");
        }
        return;
    }
    if (verb == "net") {
        output_ = ShellOutput::error;
        return print("Usa net diag / red diagnostico");
    }
    if (verb == "ifconfig" || verb == "aliseo") {
        if (verb == "aliseo" && !args.empty()) {
            output_ = ShellOutput::error;
            return print("aliseo no usa argumentos");
        }
        auto rest = args;
        while (!rest.empty() && rest.front() == ' ') rest.remove_prefix(1);
        unsigned index = 0;
        if (!rest.empty() && rest != "-a" &&
            (!starts_with(rest, "if") || !parse_number(rest.substr(2), std::numeric_limits<unsigned>::max(), index) || !index)) {
            output_ = ShellOutput::error;
            return print("Usa ifconfig [-a|ifN]");
        }
        if (!network_) {
            output_ = ShellOutput::error;
            return print("Red no disponible");
        }
        if (rest == "-a") return show_interfaces(0);
        print(network_->label());
        if (!index) {
            NetworkInfo info{};
            if (!network_->ipv4(info)) {
                lines_[1] = {"Sin interfaz IPv4 activa"};
                return;
            }
            format_ip(lines_[1], "IPv4:", info.address);
            format_ip(lines_[2], "Mascara:", info.mask);
            return;
        }
        struct Detail {
            unsigned index;
            bool found = false;
            NetworkInterface entry{};
        } detail{index};
        const auto visit = [](void *context, const NetworkInterface &entry) noexcept {
            auto &detail = *static_cast<Detail *>(context);
            if (entry.index != detail.index) return true;
            detail.entry = entry;
            detail.found = true;
            return false;
        };
        if (!network_->interfaces(visit, &detail) || !detail.found) {
            output_ = ShellOutput::error;
            lines_[1] = {"Interfaz no encontrada"};
            return;
        }
        std::snprintf(lines_[1].value.data(), columns + 1, "if%u %s", index, detail.entry.active ? "UP" : "DOWN");
        if (detail.entry.has_ipv4) {
            format_ip(lines_[2], "IPv4:", detail.entry.info.address);
            format_ip(lines_[3], "Mascara:", detail.entry.info.mask);
        } else lines_[2] = {"Sin IPv4"};
        return;
    }
    if (verb == "ping") {
        auto rest = args;
        std::string_view token, target;
        unsigned count = 1, timeout = 750;
        bool seen_count = false, seen_timeout = false, valid = true;
        while (!rest.empty()) {
            if (!take_argument(rest, token, true)) { valid = false; break; }
            if (token == "-c" || token == "-W") {
                const bool is_count = token == "-c";
                bool &seen = is_count ? seen_count : seen_timeout;
                unsigned value = 0;
                if (seen || !take_argument(rest, token) || !parse_number(token, is_count ? 10 : 3, value) || !value) {
                    valid = false;
                    break;
                }
                seen = true;
                if (is_count) count = value;
                else timeout = value * 1000;
            } else {
                target = token;
                valid = rest.empty();
                break;
            }
        }
        IPv4 address{};
        if (!valid || !parse_ipv4(target, address) || address[0] == 0 || address[0] >= 224) {
            output_ = ShellOutput::error;
            return print("Usa ping [-c 1-10] [-W 1-3] IPv4");
        }
        if (!network_) {
            output_ = ShellOutput::error;
            return print("Red no disponible");
        }
        const auto status = network_->start_ping(address, static_cast<std::uint16_t>(timeout));
        if (status != PingStart::started) {
            output_ = ShellOutput::error;
            return print(status == PingStart::busy ? "Todavia hay un ping pendiente" : "No se pudo iniciar el ping");
        }
        ping_pending_ = true;
        ping_target_ = address;
        ping_timeout_ = static_cast<std::uint16_t>(timeout);
        ping_count_ = static_cast<std::uint8_t>(count);
        ping_sent_ = 1;
        ping_received_ = 0;
        print(network_->label());
        std::snprintf(lines_[1].value.data(), columns + 1, "Ping %.*s...", static_cast<int>(target.size()), target.data());
        lines_[2] = {"ESC: cancelar"};
        return;
    }
    if (verb == "sysinfo" && args.empty()) return show_system_info();
    if (verb == "poweroff" && args.empty()) {
        if (system_ && system_->power_control_unavailable)
            return print("Apagado no disponible");
        power_pending_ = true;
        return print("Apagar Basalt OS?\nEscribe si y pulsa Enter\nESC: cancelar");
    }
    if (verb == "status" && args.empty()) return show_status();
    if (verb == "brightness" || verb == "tabaiba") {
        if (!system_) {
            output_ = ShellOutput::error;
            return print("Control de brillo no disponible");
        }
        if (!args.empty()) {
            auto value = args;
            while (!value.empty() && value.front() == ' ') value.remove_prefix(1);
            unsigned level = 0;
            if (value.size() > 3 || !parse_number(value, 100, level) || level < 10) {
                output_ = ShellOutput::error;
                return print("Usa brillo de 10 a 100");
            }
            system_->brightness = static_cast<int>(level);
        }
        std::snprintf(lines_[0].value.data(), columns + 1, "Brillo: %d%%", system_->brightness);
        if (verb == "tabaiba") lines_[1] = {"Ahorro automatico no disponible"};
        return;
    }
    if (verb == "df" && (args.empty() || args == " /sd")) {
        Card::Space info;
        const auto status = card_.space(info);
        if (status != Card::Error::none) return fail(status);
        std::snprintf(lines_[0].value.data(), columns + 1, "Total: %llu B",
                      static_cast<unsigned long long>(info.total));
        std::snprintf(lines_[1].value.data(), columns + 1, "Libre: %llu B",
                      static_cast<unsigned long long>(info.free));
        return;
    }

    auto text_args = args;
    while (!text_args.empty() && text_args.front() == ' ') text_args.remove_prefix(1);
    if (verb == "wc" || ((verb == "head" || verb == "tail") && starts_with(text_args, "-")))
        return execute_text_window(verb, args, source);
    if (verb == "note" || verb == "find" || verb == "grep")
        return execute_search(verb, text_args, source);
    if (verb == "mkdir" || verb == "touch" || verb == "cp" || verb == "mv" ||
        verb == "rm" || verb == "rmdir" || verb == "edit" || verb == "rename")
        return execute_file_change(verb, args);
    if (verb == "help")
        return show_command_help(text_args);
    if (verb == "history")
        return show_history(args);
    execute_path(verb, text_args);
}

void Shell::show_free_space(Line &line) noexcept {
    Card::Space info;
    if (card_.space(info) == Card::Error::none)
        std::snprintf(line.value.data(), columns + 1, "SD libre: %llu B",
                      static_cast<unsigned long long>(info.free));
    else line = {"SD: no disponible"};
}

void Shell::show_system_info() noexcept {
    lines_[0] = {"        /\\       Basalt OS"};
    lines_[1] = {"    ___/  \\__    Basalt Shell"};
    lines_[2] = {"___/  El Teide \\____"};
    lines_[3] = system_ && system_->simulated ? Line{"Modo: simulador"} : Line{"Modo: Basalt Shell"};
    lines_[4] = {"Pantalla: 240 x 135"};
    show_free_space(lines_[5]);
}

void Shell::show_status() noexcept {
    if (system_ && system_->simulated) {
        lines_[0] = {"SIMULADOR - datos de ejemplo"};
        lines_[1] = {"Bateria: 92%"};
        lines_[2] = {"RAM libre: 128 KiB"};
    } else {
        lines_[0] = {"Basalt OS"};
        lines_[1] = {"Bateria: no disponible"};
        const int mv = system_ && system_->battery_mv ? system_->battery_mv() : 0;
        if (mv > 0)
            std::snprintf(lines_[1].value.data(), columns + 1, "Bateria: %d mV", mv);
        lines_[2] = {"RAM: no disponible"};
    }
    if (system_ && system_->power_control_unavailable)
        lines_[5] = {"Suspension: no disponible"};
    show_free_space(lines_[3]);
    if (system_)
        std::snprintf(lines_[4].value.data(), columns + 1, "Brillo: %d%%", system_->brightness);
}

void Shell::execute_text_window(std::string_view verb, std::string_view args, std::string_view source) noexcept {
    auto rest = args;
    std::string_view flag, value, path = source;
    unsigned limit = 0;
    const bool count_only = verb == "wc";
    if (!take_argument(rest, flag, true) ||
        (count_only ? flag != "-l" :
         (flag != "-n" || !take_argument(rest, value) ||
          !parse_number(value, ShellSearch::text_line_limit, limit))) ||
        (source.empty() && !take_argument(rest, path)) || !rest.empty()) {
        output_ = ShellOutput::error;
        if (!source.empty()) return print("Usa cat ruta | wc -l");
        return print(count_only ? "Usa wc -l ruta" : "Usa -n N ruta (N: 0-24)");
    }
    const auto tool = count_only ? ShellSearch::TextTool::count_newlines :
                      verb == "head" ? ShellSearch::TextTool::head : ShellSearch::TextTool::tail;
    const auto result = search_.begin_text(card_, cwd_, tool, path, limit);
    if (result != Card::Error::none) return fail(result);
    return search_page();
}

void Shell::execute_search(std::string_view verb, std::string_view args, std::string_view source) noexcept {
    auto rest = args;
    std::string_view text, path = source;
    const bool content = verb == "grep";
    bool ignore_case = false, numbers = false, valid = true;
    if (content) {
        while (!rest.empty() && rest.front() != '"') {
            auto trial = rest;
            std::string_view option;
            if (!take_argument(trial, option, true) || option.empty() || option.front() != '-') break;
            if (option == "--") { rest = trial; break; }
            if (option.size() < 2) { valid = false; break; }
            for (const char ch : option.substr(1)) {
                if (ch == 'i' && !ignore_case) ignore_case = true;
                else if (ch == 'n' && !numbers) numbers = true;
                else { valid = false; break; }
            }
            if (!valid) break;
            rest = trial;
        }
    }
    if (!valid || !take_argument(rest, text, true) ||
        (source.empty() && (content || (verb == "find" && !rest.empty())) &&
         !take_argument(rest, path)) ||
        !rest.empty()) {
        output_ = ShellOutput::error;
        if (verb == "note") card_.disarm_safe_write();
        if (!source.empty()) return print("Usa cat ruta | grep [-in] texto");
        return print(verb == "note" ? "Usa note \"texto\"" :
                     content ? "Usa grep texto archivo" : "Usa find nombre [ruta]");
    }
    if (verb == "note") {
        Card::CopyNumber number{};
        const auto result = card_.append_note(text, &number);
        if (result != Card::Error::none) return fail(result);
        if (number) {
            print("Nota guardada en copia nueva");
            const auto saved_path = Card::copy_path(Card::CopyKind::note, number);
            std::snprintf(lines_[1].value.data(), columns+1, "%.*s", static_cast<int>(columns), saved_path.data());
            return;
        }
        return print("Nota guardada en /sd/notes.txt");
    }
    if (path.empty()) path = "/sd";
    const auto result = search_.begin(card_, cwd_, content, text, path, ignore_case);
    if (result != Card::Error::none) return fail(result);
    return search_page();
}

void Shell::execute_file_change(std::string_view verb, std::string_view args) noexcept {
    auto rest = args;
    std::string_view first, second;
    const bool pair = verb == "cp" || verb == "mv" || verb == "rename";
    if (!take_argument(rest, first) || (pair && !take_argument(rest, second)) || !rest.empty()) {
        card_.disarm_safe_write();
        output_ = ShellOutput::error;
        return print(pair ? "Usa origen y destino, sin flags" : "Usa una ruta, sin flags");
    }
    if (verb == "edit") {
        card_.disarm_safe_write(); // editor has its own confirmation, never inherits another scope
        Card::Path target;
        const auto result = card_.mutable_file(cwd_, first, target);
        if (result != Card::Error::none) return fail(result);
        modal_path_ = target;
        return;
    }
    if (verb == "rm" || verb == "rmdir") {
        if (card_.safe_write_supported()) { card_.disarm_safe_write(); return fail(Card::Error::read_only); }
        Card::Path target;
        const auto result = verb == "rmdir" ? card_.empty_directory(cwd_, first, target)
                                             : card_.mutable_file(cwd_, first, target);
        if (result != Card::Error::none) return fail(result);
        if (verb == "rmdir") {
            const auto fold = [](char ch) noexcept { return ch >= 'A' && ch <= 'Z' ? ch + 32 : ch; };
            const auto a = std::string_view(cwd());
            const auto b = std::string_view(target.data());
            if (a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(),
                  [&](char x, char y) { return fold(x) == fold(y); })) {
                output_ = ShellOutput::error;
                return print("Sal primero de esa carpeta");
            }
        }
        pending_write_ = verb == "rmdir" ? Card::Write::remove_dir : Card::Write::remove;
        remove_path_ = target;
        print(target.data());
        lines_[3] = {"Escribe si y pulsa Enter"};
        lines_[4] = {"ESC: cancelar borrado"};
        return;
    }
    using Write = Card::Write;
    const auto operation = verb == "mkdir" ? Write::mkdir : verb == "touch" ? Write::touch
                         : verb == "cp" ? Write::copy : Write::move;
    if (card_.safe_write_supported() && (operation==Write::mkdir || operation==Write::touch)) {
        Card::Path target{};
        const auto result=card_.prepare_new_write(operation,cwd_,first,target);
        if (result!=Card::Error::none) return fail(result);
        pending_write_=operation; remove_path_=target;
        print(target.data());
        std::snprintf(lines_[2].value.data(),columns+1,"%s",operation==Write::mkdir ? "Crear carpeta nueva" : "Crear archivo nuevo");
        lines_[3] = {"Escribe si y pulsa Enter"};
        lines_[4] = {"ESC: cancelar creacion"};
        return;
    }
    const auto result = card_.write(operation, cwd_, first, second);
    if (result != Card::Error::none) return fail(result);
    return print(verb == "mkdir" ? "Directorio creado" : verb == "touch" ? "Archivo creado"
               : verb == "cp" ? "Archivo copiado" : "Archivo movido");
}

void Shell::show_command_help(std::string_view name) noexcept {
    const auto *item = lookup(name);
    if (!item) if (const auto *target = local_alias(name)) {
        item = lookup(target);
        std::snprintf(lines_[3].value.data(), columns+1, "Alias local: %.*s", static_cast<int>(name.size()), name.data());
    }
    if (item) {
        item->usage.copy(lines_[0].value.data(), item->usage.size());
        item->summary.copy(lines_[1].value.data(), item->summary.size());
        pair_line(lines_[2], *item);
        return;
    }
    output_ = ShellOutput::error;
    return print("Sin ayuda para ese comando");
}

void Shell::show_events(std::string_view args) noexcept {
    constexpr unsigned per_page = rows - 1;
    constexpr unsigned max_pages = (EventLog::capacity + per_page - 1) / per_page;
    unsigned page = 1;
    std::string_view token;
    if (!args.empty() &&
        (!take_argument(args, token) || !args.empty() || !parse_number(token, max_pages, page) || !page)) {
        output_ = ShellOutput::error;
        return print("events [1-7]");
    }
    const auto *log = system_ ? system_->event_log : nullptr;
    if (!log) {
        output_ = ShellOutput::error;
        return print("Registro no disponible");
    }
    const auto first = (page - 1) * per_page;
    if (first >= log->size() && first) {
        output_ = ShellOutput::error;
        return print("Pagina sin eventos");
    }
    std::snprintf(lines_[0].value.data(), columns + 1, "RAM %zu/32 | Perdidos %lu", log->size(),
                  static_cast<unsigned long>(log->overwritten()));
    if (!log->size()) {
        lines_[1] = {{"Sin eventos"}};
        return;
    }
    for (unsigned i = 0; i < per_page; ++i) {
        const auto event = log->newest(first + i);
        if (!event) break;
        format_event(lines_[i + 1].value.data(), columns + 1, *event);
    }
}

void Shell::show_history(std::string_view args) noexcept {
    if (history_control(args)) return;
    const int shown = std::min(count_, rows);
    const int first = count_ > rows ? 1 : 0;
    if (first) lines_[0] = {"Arriba: ver historial anterior"};
    for (int i = first; i < shown; ++i) {
        const auto &item = history_at(shown - i);
        const auto length = std::strlen(item.data());
        if (length <= columns) std::copy_n(item.begin(), length, lines_[i].value.begin());
        else {
            std::copy_n(item.begin(), columns - 3, lines_[i].value.begin());
            std::copy_n("...", 3, lines_[i].value.begin() + columns - 3);
        }
    }
}

void Shell::execute_path(std::string_view verb, std::string_view path) noexcept {
    const bool reading = reads_file(verb);
    if (verb != "ls" && !reading && verb != "cd") {
        output_ = ShellOutput::unknown;
        return;
    }
    const bool long_list = verb == "ls" && (path == "-l" || starts_with(path, "-l "));
    if (long_list) {
        path.remove_prefix(2);
        while (!path.empty() && path.front() == ' ') path.remove_prefix(1);
    }
    if (path.empty() && verb == "ls") path = ".";
    if (!path.empty() && path.front() == '"' && path.size() >= 2 && path.back() == '"') {
        path.remove_prefix(1);
        path.remove_suffix(1);
    } else if (path.find('"') != path.npos) {
        output_ = ShellOutput::error;
        return print("Cierra la ruta entre comillas");
    }
    if (path.find('"') != path.npos) {
        output_ = ShellOutput::error;
        return print("Usa una sola ruta");
    }
    Card::Path resolved;
    Card::Info info;
    const auto error = card_.locate(cwd_, path, resolved, info);
    if (error != Card::Error::none) return fail(error);
    if (reading) {
        if (info.directory) return fail(Card::Error::is_directory);
        if (verb == "less") {
            modal_path_ = resolved;
            print("Visor de solo lectura");
            return;
        }
        if (verb == "tail") return tail_file(resolved, info.bytes);
        if (verb == "hex") return show_hex(resolved, 0);
        if (verb == "cat" && info.bytes > Card::text_limit) return fail(Card::Error::too_large);
        return show_file(resolved, 0, verb == "cat" ? rows : rows - 1, verb == "more");
    }
    if (!info.directory) return fail(Card::Error::not_directory);
    if (verb == "cd") { cwd_ = resolved; return print(cwd()); }
    list_directory(resolved, long_list);
}

void Shell::list_directory(const Card::Path &resolved, bool long_list) noexcept {
    output_ = ShellOutput::listing;
    struct Listing { Shell &shell; bool detailed; int count = 0; } listing{*this, long_list};
    const auto visit = [](void *context, std::string_view name, Card::Info entry) noexcept {
        auto &state = *static_cast<Listing *>(context);
        if (state.count == rows) {
            state.shell.lines_.back() = {"... Salida truncada"};
            return false;
        }
        auto &line = state.shell.lines_[state.count++];
        if (!state.detailed) {
            name.copy(line.value.data(), columns);
            line.icon = entry.directory ? Icon::directory : Icon::file;
            return true;
        }
        if (entry.directory) {
            std::snprintf(line.value.data(), columns + 1, "dir  %.*s", static_cast<int>(name.size()), name.data());
        } else {
            const int n = std::snprintf(line.value.data(), columns + 1, "%llu B ",
                                        static_cast<unsigned long long>(entry.bytes));
            if (n > 0 && n < columns) name.copy(line.value.data() + n, columns - n);
        }
        return true;
    };
    const auto error = card_.list(resolved, visit, &listing);
    if (error != Card::Error::none) return fail(error);
    if (!listing.count) print("Directorio vacio");
}
} // namespace basalt
