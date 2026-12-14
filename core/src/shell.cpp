#include "basalt/shell.hpp"

#include <algorithm>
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
    {"ls", "ls [ruta]", "Lista un directorio"},
    {"cd", "cd ruta", "Cambia de directorio"},
    {"cat", "cat ruta", "Lee un archivo de texto"},
    {"exit", "exit", "Vuelve al menu"},
};

bool starts_with(std::string_view value, std::string_view prefix) noexcept {
    return value.substr(0, prefix.size()) == prefix;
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
    if (cursor_ != length_) return false;
    const auto full = std::string_view(input(), length_);
    const auto first = full.find_first_not_of(' ');
    if (first == full.npos) return false;
    const auto space = full.find(' ', first);
    auto start = space == full.npos ? first : full.find_first_not_of(' ', space);
    if (start == full.npos) start = full.size();
    auto prefix = full.substr(start);
    std::string_view match, directory;
    bool quote = false, descend = false;
    const auto verb = space == full.npos ? std::string_view{} : full.substr(first, space - first);
    if (verb.empty() || verb == "help") {
        for (const auto &command : commands) {
            if (!starts_with(command.name, prefix)) continue;
            if (!match.empty()) return false;
            match = command.name;
        }
    } else {
        if (verb != "cd" && verb != "ls" && verb != "cat") return false;
        quote = !prefix.empty() && prefix.front() == '"';
        if (quote) prefix.remove_prefix(1);
        if (prefix.find('"') != prefix.npos) return false;
        const auto slash = prefix.rfind('/');
        if (slash != prefix.npos) {
            directory = prefix.substr(0, slash + 1);
            prefix.remove_prefix(slash + 1);
        }
        const Card::Entry *parent = &cwd();
        if (!directory.empty() && card_.resolve(cwd(), directory, parent) != Card::Error::none)
            return false;
        for (std::size_t i = 0; const auto entry = card_.child(*parent, i); ++i) {
            if (verb != "cat" && !entry->directory()) continue;
            const std::string_view name(entry->name());
            if (!starts_with(name, prefix)) continue;
            if (!match.empty()) return false;
            match = name;
            descend = entry->directory();
        }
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
    if (!length_) return Result::unchanged;
    std::string_view command(input(), length_);
    while (!command.empty() && command.front() == ' ') command.remove_prefix(1);
    while (!command.empty() && command.back() == ' ') command.remove_suffix(1);
    if (command == "exit") return Result::exit;
    if (!command.empty()) {
        for (int i = history_limit - 1; i > 0; --i) history_[i] = history_[i - 1];
        history_[0] = input_;
        if (count_ < history_limit) ++count_;
        submitted_ = input_;
        lines_ = {};
        execute(command);
    }
    input_ = {};
    length_ = cursor_ = first_visible_ = offset_ = 0;
    return Result::redraw;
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

void Shell::execute(std::string_view command) noexcept {
    if (command == "clear") return clear();
    if (command == "help") { output_ = ShellOutput::help; return; }
    output_ = ShellOutput::text;
    if (command == "pwd") return print(cwd().path);

    const auto space = command.find(' ');
    const auto verb = command.substr(0, space);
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
    if (verb != "ls" && verb != "cat" && verb != "cd") {
        output_ = ShellOutput::unknown;
        return;
    }
    auto path = command.substr(verb.size());
    while (!path.empty() && path.front() == ' ') path.remove_prefix(1);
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
    const Card::Entry *entry;
    auto error = card_.resolve(cwd(), path, entry);
    if (error == Card::Error::none) {
        if (verb == "cat") {
            std::string_view contents;
            error = card_.read(*entry, contents);
            if (error == Card::Error::none) return print(contents);
        } else if (!entry->directory()) {
            error = Card::Error::not_directory;
        } else if (verb == "cd") {
            cwd_ = entry;
            return print(entry->path);
        } else {
            output_ = ShellOutput::listing;
            for (int i = 0; i < rows; ++i) {
                const auto item = card_.child(*entry, i);
                if (!item) {
                    if (!i) print(entry == &card_.root() ? "Sin tarjeta SD" : "Directorio vacio");
                    return;
                }
                lines_[i].entry = item;
            }
            if (card_.child(*entry, rows)) lines_.back() = {"... Salida truncada"};
            return;
        }
    }
    output_ = ShellOutput::error;
    print(message(error));
}
} // namespace basalt
