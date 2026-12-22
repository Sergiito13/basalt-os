#include "basalt/apps.hpp"
#include "basalt/shell_tools.hpp"

#include <algorithm>
#include <cstdio>
#include <string_view>

namespace basalt {

void Apps::configure(AppOrder order, AppFavorites favorites, bool keep_selection) noexcept {
    const auto previous = selected();
    favorites_ = favorites;
    favorite_save_failed_ = false;
    for (std::size_t i = 0; i < order_.size(); ++i) order_[i] = static_cast<std::uint8_t>(i);
    if (order != AppOrder::original) {
        std::sort(order_.begin(), order_.end(), [&](auto left, auto right) {
            const auto &lhs = installed_apps[left];
            const auto &rhs = installed_apps[right];
            if (order == AppOrder::favorites && favorite(lhs.id) != favorite(rhs.id))
                return favorite(lhs.id);
            const auto name = std::string_view(lhs.name).compare(rhs.name);
            return name != 0 ? name < 0 : left < right;
        });
    }
    if (keep_selection) {
        for (int i = 0; i < count; ++i) {
            if (at(i).id == previous) { selection_ = i; break; }
        }
        first_row_ = std::clamp(first_row_, std::max(0, selection_ / columns - visible_rows + 1),
                               std::min(std::max(rows - visible_rows, 0), selection_ / columns));
    } else selection_ = first_row_ = 0;
}

bool Apps::move(int dx, int dy) noexcept {
    const auto row = selection_ / columns + dy;
    const auto column = selection_ % columns + dx;
    if (row < 0 || row >= rows || column < 0 || column >= columns) return false;
    int next = row * columns + column;
    if (dx == 0) next = std::min(next, count - 1);
    if (next >= count || next == selection_) return false;
    selection_ = next;
    favorite_save_failed_ = false;
    if (row < first_row_) first_row_ = row;
    if (row >= first_row_ + visible_rows) first_row_ = row - visible_rows + 1;
    return true;
}

void Apps::open() noexcept { clear_session(); }

void Apps::clear_session() noexcept {
    // Catalog, favorites and selection belong to the launcher, not to an app session.
    length_ = 0;
    text_.fill(0);
    result_.fill(0);
    subnet_.reset();
    error_ = running_ = favorite_save_failed_ = false;
    to_fahrenheit_ = true;
    started_ = accumulated_ = seconds_ = 0;
}

bool Apps::type(char16_t ch) noexcept {
    const bool digit = ch >= u'0' && ch <= u'9';
    if (selected() == AppId::calculator) {
        if (!digit && std::u16string_view(u"+-*/%() ").find(ch) == std::u16string_view::npos) return false;
    } else if (selected() == AppId::converter) {
        if (!digit && (ch != u'-' || length_ != 0)) return false;
        if (length_ >= 7) return false;
    } else if (selected() == AppId::subnet) {
        if ((!digit && ch != u'.' && ch != u'/') || length_ >= 18) return false;
    } else return false;
    if (length_ == capacity) return false;
    text_[length_++] = static_cast<char>(ch);
    subnet_.reset();
    result_[0] = 0;
    error_ = false;
    return true;
}

bool Apps::erase() noexcept {
    if (!length_) return false;
    text_[--length_] = 0;
    subnet_.reset();
    result_[0] = 0;
    error_ = false;
    return true;
}

bool Apps::activate(std::uint64_t now) noexcept {
    const auto id = selected();
    if (id == AppId::stopwatch) {
        if (running_) {
            if (now >= started_) accumulated_ += now - started_;
            running_ = false;
            seconds_ = accumulated_ / 1000;
        } else {
            started_ = now;
            running_ = true;
        }
        return true;
    }
    if (id == AppId::subnet) {
        if (!length_) return false;
        subnet_ = ipv4_subnet({text_.data(), static_cast<std::size_t>(length_)});
        error_ = !subnet_;
        return true;
    }
    if ((id != AppId::calculator && id != AppId::converter) || !length_) return false;
    std::int64_t value = 0;
    const auto status = calculate({text_.data(), static_cast<std::size_t>(length_)}, value);
    error_ = status != CalcError::none;
    if (error_) {
        const char *message = status == CalcError::zero ? "Division por cero" :
                              status == CalcError::overflow ? "Fuera de rango" : "Entrada no valida";
        std::snprintf(result_.data(), result_.size(), "%s", message);
    } else if (id == AppId::converter) {
        const auto tenth = to_fahrenheit_ ? value * 18 + 320 : (value - 32) * 50 / 9;
        const auto magnitude = tenth < 0 ? -tenth : tenth;
        std::snprintf(result_.data(), result_.size(), "%s%lld.%lld %c", tenth < 0 ? "-" : "",
            static_cast<long long>(magnitude / 10), static_cast<long long>(magnitude % 10),
            to_fahrenheit_ ? 'F' : 'C');
    } else {
        std::snprintf(result_.data(), result_.size(), "%lld", static_cast<long long>(value));
    }
    return true;
}

bool Apps::secondary() noexcept {
    switch (selected()) {
    case AppId::stopwatch:
        if (running_) return false;
        accumulated_ = seconds_ = 0;
        return true;
    case AppId::converter:
        to_fahrenheit_ = !to_fahrenheit_;
        result_[0] = 0;
        error_ = false;
        return true;
    case AppId::calculator:
    case AppId::subnet:
        subnet_.reset();
        text_ = {};
        result_ = {};
        length_ = 0;
        error_ = false;
        return true;
    default: return false;
    }
}

bool Apps::poll(std::uint64_t now) noexcept {
    if (!running_ || now < started_) return false;
    const auto next = (accumulated_ + now - started_) / 1000;
    if (next == seconds_) return false;
    seconds_ = next;
    return true;
}

} // namespace basalt
