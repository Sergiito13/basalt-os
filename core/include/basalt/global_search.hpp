#pragma once
#include "basalt/apps.hpp"
#include "basalt/settings_store.hpp"
#include "basalt/shell.hpp"
#include <array>
#include <string_view>

namespace basalt {
enum class SearchKind : std::uint8_t { app, setting, launcher, command, wifi, notifications, quick_settings };
struct SearchHit {
    SearchKind kind{};
    std::uint8_t target{};
    const char *name = "";
    const char *alternate = "";
    const char *summary = "";
    const char *arguments = "";
};

// Static public catalogue only: no files, history, credentials or heap allocation.
class GlobalSearch {
  public:
    static constexpr int capacity = 28, visible_rows = 3;
    void open(bool wifi = false) noexcept {
        clear();
        wifi_ = wifi;
        refresh();
    }
    void clear() noexcept {
        volatile char *data = query_.data();
        for (auto i = 0u; i < query_.size(); ++i)
            data[i] = 0;
        length_ = count_ = selected_ = 0;
        details_ = wifi_ = false;
    }
    const char *query() const noexcept { return query_.data(); }
    int count() const noexcept { return count_; }
    int selection() const noexcept { return selected_; }
    int first() const noexcept {
        return selected_ >= visible_rows ? selected_ - visible_rows + 1 : 0;
    }
    bool details() const noexcept { return details_; }
    void details(bool enabled) noexcept { details_ = enabled; }
    bool type(char16_t c) noexcept {
        if (details_ || length_ >= capacity)
            return false;
        // The device keyboard is ASCII; accept common Spanish accented letters as well.
        switch (c) {
        case u'\u00e1':
        case u'\u00c1':
            c = u'a';
            break;
        case u'\u00e9':
        case u'\u00c9':
            c = u'e';
            break;
        case u'\u00ed':
        case u'\u00cd':
            c = u'i';
            break;
        case u'\u00f3':
        case u'\u00d3':
            c = u'o';
            break;
        case u'\u00fa':
        case u'\u00da':
        case u'\u00fc':
        case u'\u00dc':
            c = u'u';
            break;
        }
        if (c < 32 || c > 126)
            return false;
        query_[length_++] = lower(static_cast<char>(c));
        query_[length_] = 0;
        refresh();
        return true;
    }
    bool erase() noexcept {
        if (details_ || !length_)
            return false;
        query_[--length_] = 0;
        refresh();
        return true;
    }
    bool move(int delta) noexcept {
        const int next = selected_ + delta;
        if (details_ || next < 0 || next >= count_)
            return false;
        selected_ = static_cast<std::uint8_t>(next);
        return true;
    }
    SearchHit hit(int position) const noexcept {
        if (position < 0 || position >= count_)
            return {};
        return entry(results_[static_cast<std::size_t>(position)]);
    }

  private:
    // Keep entries in navigation order as a deterministic tie breaker.
    inline static constexpr SearchHit fixed_[] = {
        {SearchKind::app, 0, "Calculadora", "calculator calc", "Utilidad"},
        {SearchKind::app, 1, "Cronometro", "stopwatch timer", "Tiempo"},
        {SearchKind::app, 2, "Conversor", "converter units", "Unidades"},
        {SearchKind::app, 3, "Monitor", "resource monitor ram memory memoria", "Sistema"},
        {SearchKind::wifi, 4, "Inspector Wi-Fi", "wifi", "Red / cobertura"},
        {SearchKind::app, 4, "Red", "wifi wi-fi network estado", "Diagnostico de red"},
        {SearchKind::app, 5, "Subredes", "subnet ip ipv4", "Red"},
        {SearchKind::setting, static_cast<std::uint8_t>(SettingsRow::brightness), "Brillo",
         "brightness pantalla display", "Ajustes de pantalla"},
        {SearchKind::setting, static_cast<std::uint8_t>(SettingsRow::battery), "Bateria",
         "battery ahorro power", "Ajustes de energia"},
        {SearchKind::setting, static_cast<std::uint8_t>(SettingsRow::accent), "Acento",
         "accent color tema theme", "Ajustes de apariencia"},
        {SearchKind::setting, static_cast<std::uint8_t>(SettingsRow::information), "Informacion",
         "information system", "Ajustes del sistema"},
        {SearchKind::setting, static_cast<std::uint8_t>(SettingsRow::timeout), "Apagado pantalla",
         "display timeout", "Ajustes de pantalla"},
        {SearchKind::setting, static_cast<std::uint8_t>(SettingsRow::dim), "Atenuar pantalla",
         "dim display", "Ajustes de pantalla"},
        {SearchKind::setting, static_cast<std::uint8_t>(SettingsRow::repeat), "Repeticion teclas",
         "key repeat", "Ajustes de teclado"},
        {SearchKind::setting, static_cast<std::uint8_t>(SettingsRow::keyboard_test),
         "Prueba teclado", "keyboard test", "Ajustes de teclado"},
        {SearchKind::setting, static_cast<std::uint8_t>(SettingsRow::app_order), "Orden apps",
         "app order favorites", "Ajustes de apps"},
        {SearchKind::setting, static_cast<std::uint8_t>(SettingsRow::unlock_destination),
         "Inicio desbloqueo", "unlock destination", "Ajustes de inicio"},
        {SearchKind::setting, static_cast<std::uint8_t>(SettingsRow::terminal), "Ajustes terminal",
         "terminal settings", "Ajustes"},
        {SearchKind::setting, static_cast<std::uint8_t>(SettingsRow::security), "Seguridad",
         "security lock", "Ajustes de sesion"},
        {SearchKind::launcher, 0, "Terminal", "shell commands comandos", "Escritorio"},
        {SearchKind::launcher, 1, "Archivos", "files explorer carpeta", "Escritorio"},
        {SearchKind::launcher, 2, "Apps", "applications launcher", "Escritorio"},
        {SearchKind::launcher, 3, "Ajustes", "settings preferences", "Escritorio"},
        {SearchKind::notifications, 0, "Notificaciones", "avisos alerts notifications", "Avisos de sesion"},
        {SearchKind::quick_settings, 0, "Ajustes rapidos", "quick settings rapidos", "Brillo y energia"},
    };
    static_assert(Apps::count == 6, "Review searchable app catalogue when installing apps");
    static constexpr int fixed_count = sizeof(fixed_) / sizeof(fixed_[0]);
    static constexpr int max_results = 96;
    static char lower(char c) noexcept { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; }
    static bool equal(std::string_view a, std::string_view b) noexcept {
        if (a.size() != b.size())
            return false;
        for (std::size_t i = 0; i < a.size(); ++i)
            if (lower(a[i]) != lower(b[i]))
                return false;
        return true;
    }
    static bool contains(std::string_view text, std::string_view q, bool prefix = false) noexcept {
        if (q.size() > text.size())
            return false;
        for (std::size_t i = 0; i + q.size() <= text.size(); ++i) {
            if (equal(text.substr(i, q.size()), q))
                return true;
            if (prefix)
                break;
        }
        return false;
    }
    SearchHit entry(int id) const noexcept {
        if (id < fixed_count)
            return fixed_[id];
        const auto cmd = Shell::catalogue_hit(id - fixed_count);
        return {SearchKind::command,
                static_cast<std::uint8_t>(id - fixed_count),
                cmd.name,
                cmd.alternate ? cmd.alternate : "",
                cmd.summary,
                cmd.arguments};
    }
    static bool word_match(std::string_view words, std::string_view q) noexcept {
        while (!words.empty()) {
            const auto end = words.find(' ');
            if (equal(words.substr(0, end), q))
                return true;
            if (end == words.npos)
                break;
            words.remove_prefix(end + 1);
        }
        return false;
    }
    int rank(const SearchHit &h, std::string_view q) const noexcept {
        if (q.empty())
            return h.kind == SearchKind::command ? 3 : 0;
        if (equal(h.name, q) || equal(h.alternate, q) || word_match(h.alternate, q))
            return 0;
        if (contains(h.name, q, true) || contains(h.alternate, q, true))
            return 1;
        if (contains(h.name, q) || contains(h.alternate, q))
            return 2;
        return contains(h.summary, q) || contains(h.arguments, q) ? 3 : -1;
    }
    void refresh() noexcept {
        const std::string_view q(query_.data(), length_);
        count_ = selected_ = 0;
        details_ = false;
        const int total = fixed_count + Shell::catalogue_count();
        for (int r = 0; r <= 3; ++r)
            for (int i = 0; i < total && count_ < max_results; ++i)
                if ((entry(i).kind != SearchKind::wifi || wifi_) && rank(entry(i), q) == r)
                    results_[count_++] = static_cast<std::uint8_t>(i);
    }
    std::array<char, capacity + 1> query_{};
    std::array<std::uint8_t, max_results> results_{};
    std::uint8_t length_ = 0, count_ = 0, selected_ = 0;
    bool details_ = false, wifi_ = false;
};
static_assert(sizeof(GlobalSearch) < 140);
} // namespace basalt
