#include "basalt/integrity.hpp"
#include "basalt/lock_flow.hpp"
#include <algorithm>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>
using namespace basalt;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #x); return 1; } } while (false)

std::string digest_hex(Sha256::Digest digest) {
    std::string text;
    for (auto byte : digest) {
        constexpr char hex[] = "0123456789abcdef";
        text += hex[byte >> 4]; text += hex[byte & 15u];
    }
    return text;
}
struct Source final : Card::Provider {
    using Error = Card::Error;
    std::string target = "abc", reference;
    std::size_t size = 3;
    bool present = true, ref_present = true, short_reads = false, fault = false, zero = false, changed = false;
    mutable unsigned reads = 0, stats = 0, largest = 0;
    unsigned writes = 0;
    bool mounted() const noexcept override { return present; }
    Error stat(const char *path, Card::Info &info) const noexcept override {
        ++stats;
        const std::string_view x(path);
        if (x == "/sd") { info = {true, 0}; return Error::none; }
        if (x == "/sd/a") { info = {false, size + (changed && reads ? 1u : 0u)}; return Error::none; }
        if (x == "/sd/ref" && ref_present) { info = {false, reference.size()}; return Error::none; }
        return Error::absent;
    }
    Error list(const char *, Card::Visit, void *) const noexcept override { return Error::absent; }
    Error space(Card::Space &) const noexcept override { return Error::absent; }
    Error read(const char *path, std::uint64_t off, char *out, std::size_t capacity, std::size_t &got) const noexcept override {
        ++reads; largest = std::max(largest, static_cast<unsigned>(capacity)); got = 0;
        if (fault) return Error::io;
        if (zero) return Error::none;
        const bool ref = std::string_view(path) == "/sd/ref";
        const auto &text = ref ? reference : target;
        const auto len = ref ? reference.size() : size;
        if (off > len) return Error::io;
        got = std::min(capacity, len - static_cast<std::size_t>(off));
        if (short_reads) got = std::min<std::size_t>(got, 1);
        for (std::size_t i = 0; i < got; ++i) {
            auto idx = static_cast<std::size_t>(off) + i;
            out[i] = idx < text.size() ? text[idx] : 'a';
        }
        return Error::none;
    }
    Error mutate(Card::Write, const char *, const char *) noexcept override { ++writes; return Error::read_only; }
    Error append_note(std::string_view) noexcept override { ++writes; return Error::read_only; }
    Error replace_text(const char *, std::string_view) noexcept override { ++writes; return Error::read_only; }
};
struct Settings final : SettingsStore {
    unsigned writes = 0;
    Read read(Record &out) noexcept override {
        SettingsValues value{};
        value.quick_lock = true;
        value.unlock_destination = UnlockDestination::terminal;
        out = encode(value);
        return Read::ready;
    }
    bool write(const Record &) noexcept override { ++writes; return true; }
};
int main() {
    constexpr std::string_view abc = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    Sha256 sha;
    CHECK(digest_hex(sha.finish()) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    sha.update("a",1); sha.update("bc",2); CHECK(digest_hex(sha.finish()) == abc);
    constexpr std::string_view long_vector = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    sha.update(long_vector.data(),long_vector.size());
    CHECK(digest_hex(sha.finish()) == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    std::string chunk(1000,'a');
    for (unsigned i=0;i<1000;++i) sha.update(chunk.data(),chunk.size());
    CHECK(digest_hex(sha.finish()) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    Source source; Card card(source); IntegrityJob job; IntegrityJob::Row row{};
    using Step = IntegrityJob::Step; using Error = Card::Error;
    std::vector<std::string> rows; bool bounded = true;
    const auto begin = [&](std::string_view ref = {}, std::string_view file = "/sd/a") {
        rows.clear(); source.reads = 0;
        return job.begin(card,Card::Path{'/'},file,ref,IntegrityJob::Mode::simulated);
    };
    const auto run = [&] {
        for (unsigned i=0;i<IntegrityJob::read_limit+20;++i) {
            const auto reads = source.reads;
            auto step = job.step(card,row);
            bounded = bounded && source.reads - reads <= 1;
            if (step == Step::row) rows.emplace_back(row.data());
            if (step == Step::end || step == Step::failed) return step;
        }
        return Step::pending;
    };
    source.reference = std::string(abc) + " *a\r\n";
    CHECK(begin("/sd/ref") == Error::none && run() == Step::end && rows.size() == 5);
    CHECK(rows[1]+rows[2] == abc && rows[3] == "Coincide con referencia");
    source.reference = std::string(64,'0');
    CHECK(begin("/sd/ref") == Error::none && run() == Step::end && rows[3] == "NO coincide referencia");
    source.reference = std::string(abc) + "  b\n";
    CHECK(begin("/sd/ref") == Error::none && run() == Step::failed && rows.empty());
    source.reference = std::string(abc) + "\n\n";
    CHECK(begin("/sd/ref") == Error::none && run() == Step::failed && rows.empty());
    source.reference = std::string(64,'z');
    CHECK(begin("/sd/ref") == Error::none && run() == Step::failed && rows.empty());
    source.ref_present = false;
    CHECK(begin("/sd/ref") == Error::none && run() == Step::end && rows[3] == "Referencia ausente: sin comparar");
    CHECK(begin("/sd/a") == Error::invalid && source.reads == 0);
    CHECK(begin({},"/sd") == Error::is_directory && source.reads == 0);
    source.size = IntegrityJob::file_limit+1;
    CHECK(begin() == Error::too_large && source.reads == 0);
    source.size = IntegrityJob::file_limit; source.target.clear();
    CHECK(begin() == Error::none && run() == Step::end && rows[1]+rows[2] == "9bc1b2a288b26af7257a36277ae3816a7d4f16e89c1e7e77d0a5c48bad62b360");
    CHECK(source.reads == 8192 && source.largest <= 128);
    source.short_reads = true;
    CHECK(begin() == Error::none && run() == Step::failed && source.reads == IntegrityJob::read_limit && rows.empty());
    source.size = 3; source.target = "abc";
    CHECK(begin() == Error::none && run() == Step::end && rows[1]+rows[2] == abc && source.reads == 3);
    source.fault = true; CHECK(begin() == Error::none && run() == Step::failed && rows.empty()); source.fault = false;
    source.zero = true; CHECK(begin() == Error::none && run() == Step::failed && rows.empty()); source.zero = false;
    source.changed = true; CHECK(begin() == Error::none && run() == Step::failed && rows.empty()); source.changed = false;
    CHECK(begin() == Error::none && job.step(card,row) == Step::pending);
    source.present = false; CHECK(job.step(card,row) == Step::failed);
    source.present = true; CHECK(job.step(card,row) == Step::end);
    CHECK(begin() == Error::none && job.step(card,row) == Step::pending); job.cancel();
    CHECK(job.step(card,row) == Step::end && bounded && source.writes == 0);
    LockFlow flow([](const void *, std::u16string_view pin) noexcept {return pin == u"qa";}, nullptr, card, true);
    Settings settings; flow.load_settings(settings);
    const auto submit = [&](std::u16string_view command) {
        for (auto c : command) if (!flow.type(c)) return false;
        return flow.press(LockKey::enter);
    };
    CHECK(submit(u"qa") && flow.screen() == LockScreen::terminal);
    source.reads = 0;
    CHECK(submit(u"integrity /sd/a") && flow.shell().utility_running());
    CHECK(flow.press(LockKey::escape) && !flow.shell().utility_pending() && source.reads == 0);
    CHECK(submit(u"integrity /sd/a") && flow.shell().utility_running());
    flow.poll_network();
    source.present = false; flow.storage_changed(false);
    CHECK(!flow.shell().utility_pending());
    const auto before_reinsert = source.reads;
    source.present = true; flow.storage_changed(true); flow.poll_network();
    CHECK(!flow.shell().utility_pending() && source.reads == before_reinsert);
    CHECK(submit(u"integrity /sd/a") && flow.shell().utility_running());
    CHECK(flow.press(LockKey::quick_lock) && flow.screen() == LockScreen::lock && !flow.shell().utility_pending());
    const auto before_unlock = source.reads;
    CHECK(submit(u"qa") && flow.screen() == LockScreen::terminal);
    flow.poll_network(); CHECK(source.reads == before_unlock && !flow.shell().utility_pending());
    CHECK(submit(u"integrity /sd/a") && flow.shell().utility_running());
    flow.observe_memory_margin(1024);
    const auto before_memory = source.reads;
    flow.poll_network();
    CHECK(!flow.shell().utility_pending() && source.reads == before_memory);
    CHECK(submit(u"integrity /sd/a") && !flow.shell().utility_pending() && source.reads == before_memory);
    CHECK(source.writes == 0 && settings.writes == 0);
    std::printf("IntegrityJob: %zu bytes; SHA-256: %zu bytes; no writes\n",sizeof(IntegrityJob),sizeof(Sha256));
}
