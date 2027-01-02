#pragma once
#include "basalt/card.hpp"

namespace basalt {
// Provider-owned, volatile and bound to the observed mount epoch. No wall
// clock or wraparound arithmetic: a backwards clock fails closed.
class SdWritePermit {
public:
    using Scope = Card::WriteScope;
    static constexpr std::uint64_t lifetime_ms = 30000;
    bool arm(Scope scope, std::uint64_t now, std::uint32_t generation) noexcept {
        revoke();
        if (scope==Scope::any || scope>Scope::edit) return false;
        scope_=scope; since_=now; generation_=generation; return true;
    }
    bool valid(Scope scope, std::uint64_t now, std::uint32_t generation) noexcept {
        if (generation!=generation_ || now<since_ || now-since_>=lifetime_ms) { revoke(); return false; }
        return scope_!=Scope::any && (scope==Scope::any || scope==scope_);
    }
    static constexpr bool path_scope(Scope scope) noexcept { return scope==Scope::mkdir || scope==Scope::touch; }
    bool bind(Scope scope, const Card::Path &path, std::uint64_t now, std::uint32_t generation) noexcept {
        if (!path_scope(scope) || !valid(scope,now,generation) || path_[0] ||
            std::string_view(path.data()).substr(0,4)!="/sd/") { revoke(); return false; }
        path_=path; return true;
    }
    bool consume(Scope scope, std::uint64_t now, std::uint32_t generation, const char *path=nullptr) noexcept {
        const bool ok=scope!=Scope::any && valid(scope,now,generation) &&
            (!path_scope(scope) || (path && path_[0] && std::string_view(path)==path_.data()));
        revoke(); return ok;
    }
    void revoke() noexcept { scope_=Scope::any; path_={}; }
private:
    std::uint64_t since_=0;
    std::uint32_t generation_=0;
    Scope scope_=Scope::any;
    Card::Path path_{};
};

// Counts raw directory entries, not only visible names. A bounded walk must
// report a limit error, never advertise a complete listing on exhaustion.
// Time checks are cooperative between SDK calls, not a blocking I/O timeout.
class SdWalkBudget {
public:
    static constexpr unsigned entries=256;
    static constexpr std::uint64_t time_ms=1500;
    explicit SdWalkBudget(std::uint64_t now) noexcept : since_(now) {}
    bool time_left(std::uint64_t now) const noexcept { return now>=since_ && now-since_<time_ms; }
    bool examine(std::uint64_t now) noexcept { return time_left(now) && examined_++<entries; }
private:
    std::uint64_t since_;
    unsigned examined_=0;
};
// Limits cumulative filesystem calls in one runtime input/poll batch.
// It cannot interrupt an SDK call already entered.
class SdBatchBudget {
public:
    static constexpr unsigned calls=128;
    static constexpr std::uint64_t time_ms=3000;
    void begin(std::uint64_t now) noexcept { since_=now; count_=0; }
    bool alive(std::uint64_t now) const noexcept { return now>=since_ && now-since_<time_ms; }
    bool step(std::uint64_t now) noexcept { return alive(now) && count_++<calls; }
private:
    std::uint64_t since_=0;
    unsigned count_=0;
};
} // namespace basalt
