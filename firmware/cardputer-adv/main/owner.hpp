#pragma once
#include "basalt/lock_flow.hpp"
#include <cstdint>

namespace basalt::device {
enum class Read { missing, valid, fault };
enum class Stage { offer, first, repeat, locked, blocked };

struct Record {
    std::uint8_t version = 1;
    std::uint8_t salt[16]{};
    std::uint8_t hash[32]{};
    std::uint8_t checksum[32]{};
};
static_assert(sizeof(Record) == 81);

inline void wipe(void *buffer, std::size_t n) {
    auto p = static_cast<volatile unsigned char *>(buffer);
    while (n--) *p++ = 0;
}

inline bool strong(std::u16string_view value) { return strong_local_key(value); }

// Persist across peripheral restarts, including the retry deadline.
template<class Backend>
class Owner {
    Backend &store;
    LockInput first, repeat;
    Stage stage = Stage::blocked;
    unsigned delay = 1;
    std::int64_t deadline = 0;
    bool rejected = false;

    Read load(Record &record) {
        const auto status = store.read(record);
        if (status != Read::valid) return status;
        std::uint8_t sum[32]{};
        const bool ok = record.version == 1 && store.digest(record, sum) &&
                        store.equal(sum, record.checksum, sizeof sum);
        wipe(sum, sizeof sum);
        return ok ? Read::valid : Read::fault;
    }

    bool check(std::u16string_view value) {
        if (stage != Stage::locked || waiting()) return false;
        Record record{};
        std::uint8_t hash[32]{};
        if (load(record) != Read::valid || !store.derive(value, record.salt, hash))
            stage = Stage::blocked;
        const bool ok = stage == Stage::locked && store.equal(hash, record.hash, sizeof hash);
        wipe(hash, sizeof hash);
        wipe(&record, sizeof record);
        if (ok) { delay = 1; deadline = 0; }
        else {
            deadline = store.now_ms() + 1000 * delay;
            if (delay < 32) delay *= 2;
        }
        return ok;
    }

  public:
    explicit Owner(Backend &backend) : store(backend) {}
    void start() {
        Record record{};
        const auto status = load(record);
        wipe(&record, sizeof record);
        stage = status == Read::missing ? Stage::offer :
                status == Read::valid ? Stage::locked : Stage::blocked;
    }
    void cancel() {
        first.clear();
        repeat.clear();
        rejected = false;
        if (stage == Stage::first || stage == Stage::repeat) stage = Stage::offer;
    }
    bool waiting() const { return store.now_ms() < deadline; }
    bool ready() const { return stage == Stage::locked && !waiting(); }
    bool blocked() const noexcept { return stage == Stage::blocked; }
    static bool verify(const void *ctx, std::u16string_view value) noexcept {
        return const_cast<Owner *>(static_cast<const Owner *>(ctx))->check(value);
    }
    static CredentialChange change(void *ctx, std::u16string_view current,
                                   std::u16string_view next) noexcept {
        auto &owner = *static_cast<Owner *>(ctx);
        if (!strong(next) || !owner.check(current)) return CredentialChange::denied;
        Record replacement{};
        // Re-use the same record format and atomic NVS commit as initial setup.
        const bool ok = owner.store.random(replacement.salt) &&
            owner.store.derive(next, replacement.salt, replacement.hash) &&
            owner.store.digest(replacement, replacement.checksum) &&
            owner.store.create(replacement);
        wipe(&replacement, sizeof replacement);
        return ok ? CredentialChange::saved : CredentialChange::io;
    }
    const char *notice() const {
        if (stage == Stage::blocked) return "Error de acceso - bloqueado";
        if (stage == Stage::offer) return "Fn+1: crear clave local";
        return waiting() ? "Espera para reintentar" : nullptr;
    }
    const char *hint() const {
        if (stage == Stage::repeat) return "Repite la clave";
        if (stage == Stage::first) return rejected ? "Clave no valida. Reintenta" :
            "12-19: letras y numero o signo";
        return nullptr;
    }
    int length() const {
        return static_cast<int>((stage == Stage::repeat ? repeat : first).value().size());
    }
    bool type(char16_t c) {
        if (stage != Stage::first && stage != Stage::repeat) return false;
        rejected = false;
        if (length() == int(LockInput::capacity)) {
            cancel();
            stage = Stage::first;
            rejected = true;
            return true;
        }
        return (stage == Stage::first ? first : repeat).append(c);
    }
    bool press(LockKey key) {
        if (stage == Stage::offer && key == LockKey::help) {
            stage = Stage::first;
            return true;
        }
        if (stage != Stage::first && stage != Stage::repeat) return false;
        if (key == LockKey::escape) { cancel(); return true; }
        if (key == LockKey::backspace)
            return (stage == Stage::first ? first : repeat).backspace();
        if (key != LockKey::enter) return false;
        const auto value = first.value();
        if (stage == Stage::first && strong(value)) {
            stage = Stage::repeat;
            return true;
        }
        if (stage == Stage::repeat && value.size() == repeat.value().size() &&
            store.equal(value.data(), repeat.value().data(), value.size() * sizeof(char16_t))) {
            Record record{}, actual{};
            const bool ok = store.read(actual) == Read::missing && store.random(record.salt) &&
                store.derive(value, record.salt, record.hash) &&
                store.digest(record, record.checksum) && store.create(record) &&
                load(actual) == Read::valid && store.equal(&record, &actual, sizeof record);
            wipe(&record, sizeof record);
            wipe(&actual, sizeof actual);
            cancel();
            stage = ok ? Stage::locked : Stage::blocked;
        } else {
            cancel();
            stage = Stage::first;
            rejected = true;
        }
        return true;
    }
};

// Re-evaluate the gate for every event, including queued keys after Enter.
template<class Backend>
class SessionInput {
    Owner<Backend> &owner;
    LockFlow &flow;
    bool overflow = false;
    bool gated() const {
        return flow.screen() == LockScreen::lock && !owner.ready();
    }
  public:
    SessionInput(Owner<Backend> &gate, LockFlow &session) : owner(gate), flow(session) {}
    LockScreen screen() const { return flow.screen(); }
    bool type(char16_t c) {
        if (gated()) return owner.type(c);
        if (flow.screen() == LockScreen::lock &&
            flow.password_length() == static_cast<int>(LockInput::capacity)) {
            overflow = true;
            return false;
        }
        return flow.type(c);
    }
    bool press(LockKey key) {
        if (gated()) return owner.press(key);
        if (overflow && key == LockKey::enter) {
            // Never authenticate a silently truncated prefix.
            while (flow.password_length()) flow.press(LockKey::backspace);
            overflow = false;
        }
        return flow.press(key);
    }
};
} // namespace basalt::device
