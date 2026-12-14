#include "basalt/shell.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace basalt {
namespace {
constexpr struct Command {
    std::string_view name, usage, summary;
} commands[] = {
    {"help", "help [comando]", "Ayuda general o de un comando"},
    {"clear", "clear", "Limpia la pantalla"},
    {"history", "history", "Muestra comandos recientes"},
    {"pwd", "pwd", "Muestra la ruta actual"},
    {"ls", "ls [-l] [ruta]", "Lista un directorio"},
    {"cd", "cd ruta", "Cambia de directorio"},
    {"cat", "cat ruta", "Lee un archivo de texto"},
    {"head", "head ruta", "Vista previa de un archivo"},
    {"more", "more ruta", "Lee por paginas; Enter avanza"},
    {"hex", "hex ruta", "Inspecciona bytes en hexadecimal"},
    {"df", "df", "Espacio total y libre en /sd"},
    {"mkdir", "mkdir ruta", "Crea un directorio en /sd"},
    {"touch", "touch ruta", "Crea un archivo vacio en /sd"},
    {"cp", "cp origen destino", "Copia sin sobrescribir"},
    {"mv", "mv origen destino", "Mueve sin sobrescribir"},
    {"rm", "rm ruta", "Borra un archivo con permiso"},
    {"status", "status", "Bateria, memoria y SD"},
    {"brightness", "brightness [10-100]", "Consulta o cambia el brillo"},
    {"open", "open archivos", "Abre Archivos"},
    {"lock", "lock", "Bloquea la pantalla"},
    {"poweroff", "poweroff", "Apaga tras confirmacion"},
    {"note", "note \"texto\"", "Anade una nota en /sd"},
    {"find", "find nombre [ruta]", "Busca nombres en la SD"},
    {"grep", "grep texto archivo", "Busca texto literal por linea"},
    {"sysinfo", "sysinfo", "El Teide y datos del sistema"},
    {"tail", "tail ruta", "Ultimas filas de un archivo"},
    {"edit", "edit ruta", "Edita texto en la SD simulada"},
    {"rmdir", "rmdir ruta", "Borra solo carpetas vacias"},
    {"exit", "exit", "Vuelve al menu"},
};

bool starts_with(std::string_view value, std::string_view prefix) noexcept {
    return value.substr(0, prefix.size()) == prefix;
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
} // namespace

void Shell::follow_cursor() noexcept {
    first_visible_ = std::clamp(first_visible_, std::max(0, cursor_ - visible_input),
                               std::min(cursor_, std::max(0, length_ - visible_input)));
}

bool Shell::type(char16_t ch) noexcept {
    if (ch < 32 || ch > 126 || length_ == capacity) return false;
    std::memmove(input_.data() + cursor_ + 1, input_.data() + cursor_, length_ - cursor_ + 1);
    input_[cursor_++] = static_cast<char>(ch);
    ++length_;
    follow_cursor();
    return true;
}

bool Shell::backspace() noexcept {
    if (!cursor_) return false;
    std::memmove(input_.data() + cursor_ - 1, input_.data() + cursor_, length_ - cursor_ + 1);
    --cursor_;
    --length_;
    follow_cursor();
    return true;
}

bool Shell::move(bool right) noexcept {
    if (right ? cursor_ == length_ : cursor_ == 0) return false;
    cursor_ += right ? 1 : -1;
    follow_cursor();
    return true;
}

bool Shell::complete() noexcept {
    if (confirming_remove() || confirming_poweroff() || cursor_ != length_) return false;
    const auto full = std::string_view(input(), length_);
    const auto first = full.find_first_not_of(' ');
    if (first == full.npos) return false;
    const auto space = full.find(' ', first);
    auto start = space == full.npos ? first : full.find_first_not_of(' ', space);
    if (start == full.npos) start = full.size();
    auto prefix = full.substr(start);
    std::string_view match, directory;
    std::array<char, Card::name_limit + 1> found{};
    bool quote = false, descend = false;
    const auto verb = space == full.npos ? std::string_view{} : full.substr(first, space - first);
    if (verb.empty() || verb == "help") {
        for (const auto &command : commands) {
            if (!starts_with(command.name, prefix)) continue;
            if (!match.empty()) return false;
            match = command.name;
        }
    } else {
        const bool reading = verb == "cat" || verb == "head" || verb == "more" ||
                             verb == "tail" || verb == "edit" || verb == "hex";
        if (!reading && verb != "cd" && verb != "ls" && verb != "rmdir") return false;
        if (verb == "ls" && starts_with(prefix, "-l ")) {
            start = full.find_first_not_of(' ', start + 3);
            if (start == full.npos) start = full.size();
            prefix = full.substr(start);
        }
        quote = !prefix.empty() && prefix.front() == '"';
        if (quote) prefix.remove_prefix(1);
        if (prefix.find('"') != prefix.npos) return false;
        const auto slash = prefix.rfind('/');
        if (slash != prefix.npos) {
            directory = prefix.substr(0, slash + 1);
            prefix.remove_prefix(slash + 1);
        }
        Card::Path parent;
        Card::Info info;
        if (card_.locate(cwd_, directory.empty() ? "." : directory, parent, info) != Card::Error::none)
            return false;
        struct Search {
            std::string_view prefix;
            decltype(found) &found_name;
            bool directories_only, matched = false, ambiguous = false, directory = false;
        } search{prefix, found, !reading};
        const auto visit = [](void *context, std::string_view name, Card::Info entry) noexcept {
            auto &state = *static_cast<Search *>(context);
            if ((state.directories_only && !entry.directory) ||
                name.size() > Card::name_limit || !starts_with(name, state.prefix)) return true;
            if (state.matched) { state.ambiguous = true; return false; }
            name.copy(state.found_name.data(), name.size());
            state.matched = true;
            state.directory = entry.directory;
            return true;
        };
        if (card_.list(parent, visit, &search) != Card::Error::none || search.ambiguous)
            return false;
        match = found.data();
        descend = search.directory;
        quote = quote || directory.find(' ') != directory.npos || match.find(' ') != match.npos;
    }
    if (match.empty()) return false;
    const auto size = start + quote + directory.size() + match.size() + 1;
    if (size > capacity) return false;
    auto next = input_;
    auto out = next.data() + start;
    if (quote) *out++ = '"';
    if (!directory.empty()) out = std::copy(directory.begin(), directory.end(), out);
    out = std::copy(match.begin(), match.end(), out);
    *out++ = descend ? '/' : quote ? '"' : ' ';
    *out = 0;
    input_ = next;
    length_ = cursor_ = static_cast<int>(size);
    follow_cursor();
    return true;
}

void Shell::clear() noexcept {
    input_ = {};
    length_ = cursor_ = first_visible_ = offset_ = 0;
    show(ShellOutput::cleared);
}

bool Shell::recall(bool older) noexcept {
    if (confirming_remove() || confirming_poweroff()) return false;
    if (older ? offset_ == count_ : offset_ == 0) return false;
    if (!offset_) { draft_ = input_; draft_cursor_ = cursor_; }
    offset_ += older ? 1 : -1;
    input_ = offset_ ? history_[offset_ - 1] : draft_;
    length_ = static_cast<int>(std::strlen(input()));
    cursor_ = offset_ ? length_ : draft_cursor_;
    follow_cursor();
    return true;
}

Shell::Result Shell::submit() noexcept {
    if (!length_) {
        if (searching()) { search_page(); return Result::redraw; }
        if (!paging_) return Result::unchanged;
        if (hex_page_) show_hex(page_path_, next_offset_);
        else show_file(page_path_, next_offset_, rows - 1, true);
        return Result::redraw;
    }
    std::string_view command(input(), length_);
    while (!command.empty() && command.front() == ' ') command.remove_prefix(1);
    while (!command.empty() && command.back() == ' ') command.remove_suffix(1);
    if (confirming_remove()) {
        const auto target = remove_path_;
        const bool confirmed = command == "si";
        cancel_remove();
        lines_ = {};
        if (confirmed) {
            const auto operation = remove_dir_ ? Card::Write::remove_dir : Card::Write::remove;
            const auto result = card_.write(operation, cwd_, target.data());
            if (result != Card::Error::none) fail(result);
            else print(remove_dir_ ? "Carpeta borrada" : "Archivo borrado");
        } else {
            print("Borrado cancelado");
        }
        return Result::redraw;
    }
    if (confirming_poweroff()) {
        const bool confirmed = command == "si";
        cancel_poweroff();
        return confirmed ? Result::power_off : Result::redraw;
    }
    if (command == "exit") return Result::exit;
    if (command == "lock") return Result::lock;
    if (command == "open archivos") {
        input_ = {};
        length_ = cursor_ = first_visible_ = offset_ = 0;
        show(ShellOutput::cleared);
        return Result::open_files;
    }
    edit_path_ = {};
    if (!command.empty()) {
        for (int i = history_limit - 1; i > 0; --i) history_[i] = history_[i - 1];
        history_[0] = input_;
        if (count_ < history_limit) ++count_;
        submitted_ = input_;
        lines_ = {};
        paging_ = false;
        search_.cancel();
        execute(command);
    }
    input_ = {};
    length_ = cursor_ = first_visible_ = offset_ = 0;
    return edit_path_[0] ? Result::open_editor : Result::redraw;
}

void Shell::cancel_page() noexcept {
    clear();
    output_ = ShellOutput::text;
    print("Lectura cancelada");
}

void Shell::cancel_remove() noexcept {
    remove_path_ = {};
    input_ = {};
    length_ = cursor_ = first_visible_ = offset_ = 0;
    lines_ = {};
    output_ = ShellOutput::text;
    print("Borrado cancelado");
}

void Shell::cancel_poweroff() noexcept {
    clear();
    output_ = ShellOutput::text;
    print("Apagado cancelado");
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
        if (!size || size > amount) return fail(Card::Error::io);
        for (std::size_t i = 0; i < size && line < limit;) {
            const auto ch = static_cast<unsigned char>(block[i]);
            if (ch == '\n') { ++line; col = 0; }
            else if (ch != '\r') {
                if (ch < 32 && ch != '\t') return fail(Card::Error::binary);
                if (col == columns) {
                    ++line;
                    col = 0;
                    if (line == limit) break;
                }
                lines_[line].value[col++] = ch == '\t' ? ' ' : ch < 127 ? static_cast<char>(ch) : '?';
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
    for (std::size_t read = 0; read < amount;) {
        std::size_t count = 0;
        const auto error = card_.read_block(resolved, offset + read, block.data() + read, amount - read, count);
        if (error != Card::Error::none) return fail(error);
        if (!count || count > amount - read) return fail(Card::Error::io);
        read += count;
    }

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
                if (ch < 32 && ch != '\t') return fail(Card::Error::binary);
                if (length == suffix.size()) clipped = true;
                else suffix[length++] = ch == '\t' ? ' ' : ch < 127 ? static_cast<char>(ch) : '?';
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
    clear();
    output_ = ShellOutput::text;
    print("Busqueda cancelada");
}

void Shell::search_page() noexcept {
    static_assert(ShellSearch::rows + 1 == rows && ShellSearch::columns == columns);
    ShellSearch::Page page;
    const auto error = search_.advance(card_, page);
    if (error != Card::Error::none) return fail(error);
    lines_ = {};
    output_ = ShellOutput::text;
    for (int i = 0; i < ShellSearch::rows; ++i) lines_[i].value = page[i];
    if (searching()) lines_.back() = {"Enter: seguir  ESC: cancelar"};
    else lines_.back() = search_.matched() ? Line{"Fin de la busqueda"} : Line{"Sin coincidencias"};
}

void Shell::execute(std::string_view command) noexcept {
    if (command == "clear") return clear();
    if (command == "help") { output_ = ShellOutput::help; return; }
    output_ = ShellOutput::text;
    if (command == "pwd") return print(cwd());
    if (command == "sysinfo") {
        lines_[0] = {"        /\\       Basalt OS"};
        lines_[1] = {"    ___/  \\__    Basalt Shell"};
        lines_[2] = {"___/  El Teide \\____"};
        lines_[3] = system_ && system_->simulated ? Line{"Modo: simulador"} : Line{"Modo: Basalt Shell"};
        lines_[4] = {"Pantalla: 240 x 135"};
        Card::Space info;
        if (card_.space(info) == Card::Error::none)
            std::snprintf(lines_[5].value.data(), columns + 1, "SD libre: %llu B",
                          static_cast<unsigned long long>(info.free));
        else lines_[5] = {"SD: no disponible"};
        return;
    }
    if (command == "poweroff") {
        power_pending_ = true;
        return print("Apagar Basalt OS?\nEscribe si y pulsa Enter\nESC: cancelar");
    }
    if (command == "status") {
        if (system_ && system_->simulated) {
            lines_[0] = {"SIMULADOR - datos de ejemplo"};
            lines_[1] = {"Bateria: 92%"};
            lines_[2] = {"RAM libre: 128 KiB"};
        } else {
            lines_[0] = {"Basalt OS"};
            lines_[1] = {"Bateria: no disponible"};
            lines_[2] = {"RAM: no disponible"};
        }
        Card::Space info;
        if (card_.space(info) == Card::Error::none)
            std::snprintf(lines_[3].value.data(), columns + 1, "SD libre: %llu B",
                          static_cast<unsigned long long>(info.free));
        else lines_[3] = {"SD: no disponible"};
        if (system_)
            std::snprintf(lines_[4].value.data(), columns + 1, "Brillo: %d%%", system_->brightness);
        return;
    }
    if (command == "brightness" || starts_with(command, "brightness ")) {
        if (!system_) {
            output_ = ShellOutput::error;
            return print("Control de brillo no disponible");
        }
        if (command != "brightness") {
            auto value = command.substr(10);
            while (!value.empty() && value.front() == ' ') value.remove_prefix(1);
            int level = 0;
            bool valid = !value.empty() && value.size() <= 3;
            for (char ch : value) {
                if (!valid || ch < '0' || ch > '9') { valid = false; break; }
                level = level * 10 + ch - '0';
            }
            if (!valid || level < 10 || level > 100) {
                output_ = ShellOutput::error;
                return print("Usa brillo de 10 a 100");
            }
            system_->brightness = level;
        }
        std::snprintf(lines_[0].value.data(), columns + 1, "Brillo: %d%%", system_->brightness);
        return;
    }
    if (command == "df" || command == "df /sd") {
        Card::Space info;
        const auto status = card_.space(info);
        if (status != Card::Error::none) return fail(status);
        std::snprintf(lines_[0].value.data(), columns + 1, "Total: %llu B",
                      static_cast<unsigned long long>(info.total));
        std::snprintf(lines_[1].value.data(), columns + 1, "Libre: %llu B",
                      static_cast<unsigned long long>(info.free));
        return;
    }

    const auto space = command.find(' ');
    const auto verb = command.substr(0, space);
    if (verb == "note" || verb == "find" || verb == "grep") {
        auto rest = command.substr(verb.size());
        std::string_view text, path;
        const bool content = verb == "grep";
        if (!take_argument(rest, text, true) ||
            ((content || (verb == "find" && !rest.empty())) && !take_argument(rest, path)) ||
            !rest.empty()) {
            output_ = ShellOutput::error;
            return print(verb == "note" ? "Usa note \"texto\"" :
                         content ? "Usa grep texto archivo" : "Usa find nombre [ruta]");
        }
        if (verb == "note") {
            const auto result = card_.append_note(text);
            if (result != Card::Error::none) return fail(result);
            return print("Nota guardada en /sd/notes.txt");
        }
        if (path.empty()) path = "/sd";
        const auto result = search_.begin(card_, cwd_, content, text, path);
        if (result != Card::Error::none) return fail(result);
        return search_page();
    }
    if (verb == "mkdir" || verb == "touch" || verb == "cp" || verb == "mv" ||
        verb == "rm" || verb == "rmdir" || verb == "edit") {
        auto rest = command.substr(verb.size());
        std::string_view first, second;
        const bool pair = verb == "cp" || verb == "mv";
        if (!take_argument(rest, first) || (pair && !take_argument(rest, second)) || !rest.empty()) {
            output_ = ShellOutput::error;
            return print(pair ? "Usa origen y destino, sin flags" : "Usa una ruta, sin flags");
        }
        if (verb == "edit") {
            Card::Path target;
            const auto result = card_.mutable_file(cwd_, first, target);
            if (result != Card::Error::none) return fail(result);
            edit_path_ = target;
            return;
        }
        if (verb == "rm" || verb == "rmdir") {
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
            remove_dir_ = verb == "rmdir";
            remove_path_ = target;
            print(target.data());
            lines_[3] = {"Escribe si y pulsa Enter"};
            lines_[4] = {"ESC: cancelar borrado"};
            return;
        }
        using Write = Card::Write;
        const auto operation = verb == "mkdir" ? Write::mkdir : verb == "touch" ? Write::touch
                             : verb == "cp" ? Write::copy : Write::move;
        const auto result = card_.write(operation, cwd_, first, second);
        if (result != Card::Error::none) return fail(result);
        return print(verb == "mkdir" ? "Directorio creado" : verb == "touch" ? "Archivo creado"
                   : verb == "cp" ? "Archivo copiado" : "Archivo movido");
    }
    if (verb == "help") {
        auto name = command.substr(verb.size());
        while (!name.empty() && name.front() == ' ') name.remove_prefix(1);
        for (const auto &item : commands) {
            if (item.name != name) continue;
            item.usage.copy(lines_[0].value.data(), item.usage.size());
            item.summary.copy(lines_[1].value.data(), item.summary.size());
            return;
        }
        output_ = ShellOutput::error;
        return print("Sin ayuda para ese comando");
    }
    if (command == "history") {
        const int shown = std::min(count_, rows);
        const int first = count_ > rows ? 1 : 0;
        if (first) lines_[0] = {"Arriba: ver historial anterior"};
        for (int i = first; i < shown; ++i) {
            const auto &item = history_[shown - 1 - i];
            const auto length = std::strlen(item.data());
            if (length <= columns) std::copy_n(item.begin(), length, lines_[i].value.begin());
            else {
                std::copy_n(item.begin(), columns - 3, lines_[i].value.begin());
                std::copy_n("...", 3, lines_[i].value.begin() + columns - 3);
            }
        }
        return;
    }
    const bool reading = verb == "cat" || verb == "head" || verb == "more" || verb == "tail" || verb == "hex";
    if (verb != "ls" && !reading && verb != "cd") {
        output_ = ShellOutput::unknown;
        return;
    }
    auto path = command.substr(verb.size());
    while (!path.empty() && path.front() == ' ') path.remove_prefix(1);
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
    auto error = card_.locate(cwd_, path, resolved, info);
    if (error != Card::Error::none) return fail(error);
    if (reading) {
        if (info.directory) return fail(Card::Error::is_directory);
        if (verb == "tail") return tail_file(resolved, info.bytes);
        if (verb == "hex") return show_hex(resolved, 0);
        if (verb == "cat" && info.bytes > Card::text_limit) return fail(Card::Error::too_large);
        return show_file(resolved, 0, verb == "cat" ? rows : rows - 1, verb == "more");
    }
    if (!info.directory) return fail(Card::Error::not_directory);
    if (verb == "cd") { cwd_ = resolved; return print(cwd()); }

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
    error = card_.list(resolved, visit, &listing);
    if (error != Card::Error::none) return fail(error);
    if (!listing.count) print("Directorio vacio");
}
} // namespace basalt
