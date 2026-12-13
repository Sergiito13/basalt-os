#include "basalt/shell.hpp"

#include <algorithm>
#include <cstring>

namespace basalt {
namespace {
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

void Shell::clear() noexcept {
    input_ = {};
    length_ = offset_ = 0;
    show(ShellOutput::cleared);
}

bool Shell::recall(bool older) noexcept {
    if (older ? offset_ == count_ : offset_ == 0) return false;
    if (!offset_) draft_ = input_;
    offset_ += older ? 1 : -1;
    input_ = offset_ ? history_[offset_ - 1] : draft_;
    length_ = static_cast<int>(std::strlen(input()));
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
    length_ = offset_ = 0;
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
    if (verb != "ls" && verb != "cat" && verb != "cd") {
        output_ = ShellOutput::unknown;
        return;
    }
    auto path = command.substr(verb.size());
    while (!path.empty() && path.front() == ' ') path.remove_prefix(1);
    if (path.empty() && verb == "ls") path = ".";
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
