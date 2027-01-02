#include "sd_card.hpp"
#include "watchdog_runtime.hpp"
#include "basalt/sd_publish.hpp"
#include "basalt/utf8.hpp"

#include "driver/sdspi_host.h"
#include "esp_vfs_fat.h"
#include "esp_timer.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <limits>
#include <algorithm>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

namespace basalt::device {
namespace {
constexpr spi_host_device_t host_id = SPI2_HOST;
constexpr char mount_path[] = "/sd";
using Error = Card::Error;
std::uint64_t monotonic_ms() noexcept { return static_cast<std::uint64_t>(esp_timer_get_time())/1000; }

Error io_error() noexcept {
    if (errno == ENOENT) return Error::absent;
    if (errno == ENOTDIR) return Error::not_directory;
    return Error::io;
}

Error mutation_error() noexcept {
    switch (errno) {
    case EEXIST: return Error::exists;
    case ENOSPC: return Error::full;
    case EACCES: case EROFS: return Error::read_only;
    case ENOENT: return Error::absent;
    case ENOTDIR: return Error::not_directory;
    case EINVAL: case ENAMETOOLONG: return Error::invalid;
    default: return Error::write_io;
    }
}

// The physical provider also checks the normalized boundary. No path outside
// /sd, ambiguous FAT aliases, unsupported characters or overlong names.
bool safe_target(const char *path) noexcept {
    if (!path) return false;
    std::string_view rest(path);
    if (rest.size() > Card::path_limit || rest.substr(0,4)!="/sd/") return false;
    rest.remove_prefix(4);
    if (rest.empty() || rest.back()=='/') return false;
    while (!rest.empty()) {
        const auto slash=rest.find('/');
        const auto name=rest.substr(0,slash);
        if (name.empty() || name.size()>Card::name_limit || name.back()=='.' || name.back()==' ') return false;
        for (const char c:name)
            if (c<32 || c>126 || std::string_view{":\\\"*?<>|"}.find(c)!=std::string_view::npos) return false;
        rest.remove_prefix(slash==rest.npos ? rest.size() : slash+1);
    }
    return true;
}
struct PosixFileIo {
    void *context;
    bool (*allowed)(void*) noexcept;
    int open_exclusive(const char *path, Error &error) noexcept {
        if (!allowed(context)) { error=Error::write_io; return -1; }
        const int fd=::open(path,O_WRONLY|O_CREAT|O_EXCL,0600);
        error=fd<0 ? mutation_error() : Error::none;
        return fd;
    }
    int open_read(const char *path) noexcept { return allowed(context) ? ::open(path,O_RDONLY) : -1; }
    std::ptrdiff_t write(int fd,const char *data,std::size_t n) noexcept { return allowed(context) ? ::write(fd,data,n) : -1; }
    std::ptrdiff_t read(int fd,char *data,std::size_t n) noexcept { return allowed(context) ? ::read(fd,data,n) : -1; }
    bool sync(int fd) noexcept { return allowed(context) && ::fsync(fd)==0; }
    bool close(int fd) noexcept { return ::close(fd)==0; }
};
} // namespace

esp_err_t SdCard::mount() noexcept {
    WatchdogActivity activity(WatchdogPhase::sd_read);
    if (ejected_ || sd_quarantined()) return ESP_ERR_INVALID_STATE;
    if (mounted()) return ESP_OK;
    if (lease_.pending()) {
        unmount();
        if (lease_.pending()) return ESP_ERR_INVALID_STATE;
    }
    io_fault_ = false;
    spi_bus_config_t bus{};
    bus.mosi_io_num = 14;
    bus.miso_io_num = 39;
    bus.sclk_io_num = 40;
    bus.quadwp_io_num = -1;
    bus.quadhd_io_num = -1;
    bus.data4_io_num = bus.data5_io_num = bus.data6_io_num = bus.data7_io_num = -1;
    auto err = spi_bus_initialize(host_id, &bus, SPI_DMA_CH_AUTO);
    if (err != ESP_OK) return err;
    lease_.acquired_bus();

    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = host_id;
    sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot.host_id = host_id;
    slot.gpio_cs = GPIO_NUM_12;
    esp_vfs_fat_mount_config_t config{};
    config.format_if_mount_failed = false;
    config.max_files = 2;
    config.disk_status_check_enable = true;
    err = esp_vfs_fat_sdspi_mount(mount_path, &host, &slot, &config, &card_);
    if (err != ESP_OK) {
        card_ = nullptr;
        unmount();
    } else {
        lease_.acquired_child();
        lease_.enable();
        ++generation_;
    }
    return err;
}

void SdCard::unmount() noexcept {
    WatchdogActivity activity(WatchdogPhase::sd_read);
    disarm_safe_write(); ++generation_;
    lease_.release([&] {
        if (esp_vfs_fat_sdcard_unmount(mount_path, card_) != ESP_OK) return false;
        card_ = nullptr;
        return true;
    }, [] { return spi_bus_free(host_id) == ESP_OK; });
}

Card::StorageState SdCard::storage_state() const noexcept {
    using State = Card::StorageState;
    if (ejected_ || sd_quarantined()) return lease_.pending() ? State::cleanup_pending : State::ejected;
    return mounted() ? State::mounted : State::unavailable;
}

Error SdCard::eject() noexcept {
    ejected_ = true;
    ++control_revision_;
    unmount();
    return lease_.pending() ? Error::io : Error::none;
}

Error SdCard::reconnect() noexcept {
    disarm_safe_write();
    if (sd_quarantined()) return Error::io;
    // Never claim a successful eject while a child or bus is still owned.
    if (ejected_ && lease_.pending()) return Error::io;
    ejected_ = false;
    ++control_revision_;
    return mount() == ESP_OK ? Error::none : Error::io;
}

void SdCard::begin_batch() noexcept { batch_.begin(monotonic_ms()); }

Error SdCard::stat(const char *path, Card::Info &info) const noexcept {
    WatchdogActivity activity(WatchdogPhase::sd_read);
    if (!mounted()) return Error::missing;
    struct stat value{};
    if (io_fault_) return Error::io;
    if (!batch_.step(monotonic_ms())) { permit_.revoke(); return Error::too_large; }
    if (::stat(path, &value) != 0) return track(io_error());
    if (!batch_.alive(monotonic_ms())) { permit_.revoke(); return Error::too_large; }
    if (!S_ISDIR(value.st_mode) && !S_ISREG(value.st_mode)) return Error::invalid;
    const bool directory = S_ISDIR(value.st_mode) != 0;
    if (!directory && value.st_size < 0) return Error::too_large;
    info = {directory, directory ? 0u : static_cast<std::uint64_t>(value.st_size)};
    return Error::none;
}

Error SdCard::list(const char *path, Card::Visit visit, void *ctx) const noexcept {
    WatchdogActivity activity(WatchdogPhase::sd_read);
    if (!mounted()) return Error::missing;
    if (!healthy()) return Error::io;
    if (!batch_.step(monotonic_ms())) { permit_.revoke(); return Error::too_large; }
    SdWalkBudget budget(monotonic_ms());
    DIR *dir = opendir(path);
    if (!dir) return track(io_error());
    Error result = Error::none;
    const auto base = std::strlen(path);
    while (true) {
        if (!budget.time_left(monotonic_ms()) || !batch_.alive(monotonic_ms())) { result=Error::too_large; break; }
        errno = 0;
        const auto *entry = readdir(dir);
        if (!entry) {
            if (errno) result = io_error();
            break;
        }
        if (!budget.examine(monotonic_ms())) { result=Error::too_large; break; }
        const std::string_view name(entry->d_name);
        if (name.empty() || name == "." || name == ".." || name.size() > Card::name_limit ||
            name.size() + base + 1 > Card::path_limit || name.back() == '.' ||
            name.back() == ' ') continue;
        bool printable = true;
        for (char c : name) {
            if (c < 32 || c > 126 || c == ':' || c == '"' || c == '/' || c == '\\') printable = false;
        }
        if (!printable) continue;
        Card::Path full{};
        std::memcpy(full.data(), path, base);
        full[base] = '/';
        name.copy(full.data() + base + 1, name.size());
        Card::Info info;
        result = stat(full.data(), info);
        if (result != Error::none || !visit(ctx, name, info)) break;
    }
    if (closedir(dir)!=0 || !healthy()) result=Error::io;
    else if (!budget.time_left(monotonic_ms()) || !batch_.alive(monotonic_ms())) result=Error::too_large;
    if (result != Error::none) permit_.revoke();
    return track(result);
}

Error SdCard::read(const char *path, std::uint64_t offset, char *out, std::size_t capacity,
                   std::size_t &size) const noexcept {
    WatchdogActivity activity(WatchdogPhase::sd_read);
    size = 0;
    if (!mounted()) return Error::missing;
    if (offset > static_cast<std::uint64_t>(std::numeric_limits<long>::max())) { permit_.revoke(); return Error::too_large; }
    if (capacity>Card::editor_limit || !out) { permit_.revoke(); return Error::too_large; }
    if (!healthy()) return Error::io;
    if (!batch_.step(monotonic_ms())) { permit_.revoke(); return Error::too_large; }
    const auto start=monotonic_ms();
    auto *file = std::fopen(path, "rb");
    if (!file) return track(io_error());
    Error result = Error::none;
    if (std::fseek(file, static_cast<long>(offset), SEEK_SET) != 0) result = io_error();
    else {
        size = std::fread(out, 1, capacity, file);
        if (std::ferror(file)) result = Error::io;
    }
    if (std::fclose(file)!=0 || !healthy()) result=Error::io;
    else if (monotonic_ms()-start>=SdWalkBudget::time_ms || !batch_.alive(monotonic_ms())) result=Error::too_large;
    if (result != Error::none) { size = 0; permit_.revoke(); }
    return track(result);
}

bool SdCard::healthy() const noexcept {
    WatchdogActivity activity(WatchdogPhase::sd_read);
    if (!mounted() || io_fault_) { permit_.revoke(); return false; }
    if (sdmmc_get_status(card_)!=ESP_OK) { track(Error::io); return false; }
    return true;
}
bool SdCard::safe_write_armed(Card::WriteScope scope) const noexcept {
    return mounted() && !io_fault_ && permit_.valid(scope,monotonic_ms(),generation_);
}
Error SdCard::arm_safe_write(Card::WriteScope scope) noexcept {
    disarm_safe_write();
    if (!mounted()) return Error::missing;
    if (!healthy()) return Error::io;
    return permit_.arm(scope,monotonic_ms(),generation_) ? Error::none : Error::invalid;
}
Error SdCard::bind_safe_write(Card::WriteScope scope,const Card::Path &path) noexcept {
    if (!safe_target(path.data()) || !healthy()) { permit_.revoke(); return Error::read_only; }
    return permit_.bind(scope,path,monotonic_ms(),generation_) ? Error::none : Error::read_only;
}
Error SdCard::consume_write(Card::WriteScope scope,const char *path) noexcept {
    const bool authorized=permit_.consume(scope,monotonic_ms(),generation_,path);
    if (!mounted()) return Error::missing;
    if (!authorized) return Error::read_only;
    if (!healthy()) return Error::io;
    write_started_=monotonic_ms(); write_generation_=generation_;
    return Error::none;
}
bool SdCard::within_write_budget() const noexcept {
    const auto before=monotonic_ms();
    if (write_generation_!=generation_ || before<write_started_ || before-write_started_>=3000 ||
        !batch_.alive(before) || !healthy()) return false;
    const auto after=monotonic_ms();
    return after>=write_started_ && after-write_started_<3000 && batch_.alive(after);
}

Error SdCard::mutate(Card::Write operation, const char *, const char *target) noexcept {
    WatchdogActivity activity(WatchdogPhase::sd_write);
    const auto allowed=consume_write(operation==Card::Write::mkdir ? Card::WriteScope::mkdir :
        operation==Card::Write::touch ? Card::WriteScope::touch : Card::WriteScope::any,target);
    if (allowed!=Error::none) return allowed;
    if (operation!=Card::Write::mkdir && operation!=Card::Write::touch) return Error::read_only;
    if (!safe_target(target)) return Error::invalid;
    Card::Info info{};
    const auto prior=stat(target,info);
    if (prior==Error::none) return Error::exists;
    if (prior!=Error::absent) return prior;
    if (operation==Card::Write::touch) return track(create_verified(target,{}));
    if (!within_write_budget()) return track(Error::write_io);
    if (::mkdir(target,0775)!=0) return track(mutation_error());
    if (!within_write_budget() || stat(target,info)!=Error::none || !info.directory || !within_write_budget()) return track(Error::write_io);
    return Error::none;
}

// On error leave any partial, exclusively created file for deliberate manual
// recovery; never unlink or truncate a path whose identity may have changed.
Error SdCard::create_verified(const char *target, std::string_view text) noexcept {
    if (!safe_target(target) || text.size()>Card::editor_limit) return Error::invalid;
    if (!within_write_budget()) return Error::write_io;
    PosixFileIo io{this,[](void *ctx) noexcept { return static_cast<SdCard*>(ctx)->within_write_budget(); }};
    const auto result=create_verified_exclusive(io,target,text);
    return within_write_budget() ? result : Error::write_io;
}

Error SdCard::rename_new(const char *from, const char *to) noexcept {
    if (!safe_target(from) || !safe_target(to)) return Error::invalid;
    if (!within_write_budget()) return Error::write_io;
    Card::Info info{};
    const auto prior=stat(to,info);
    if (prior==Error::none) return Error::exists;
    if (prior!=Error::absent) return prior;
    // ESP-IDF 5.5.7 vfs_fat_rename delegates to f_rename, which does not
    // replace an existing target. Do not retry with unlink or another name.
    if (!within_write_budget()) return Error::write_io;
    const int result=std::rename(from,to);
    if (result!=0) return mutation_error();
    return within_write_budget() ? Error::none : Error::write_io;
}

Error SdCard::save_new_text(Card::CopyKind kind, std::string_view text,
                            Card::CopyNumber &number) noexcept {
    WatchdogActivity activity(WatchdogPhase::sd_write);
    number=0;
    const auto allowed=consume_write(Card::copy_scope(kind));
    if (allowed!=Error::none) return allowed;
    if (!Card::copy_path(kind,1)[0]) return Error::invalid;
    if (text.size()>Card::editor_limit) return Error::too_large;
    if (!utf8::text(text,true)) return Error::binary;
    WriteIo io{*this};
    const auto result=publish_new_text(io,kind,text,number);
    if (!within_write_budget()) { number=0; return track(Error::write_io); }
    return track(result);
}

Error SdCard::space(Card::Space &out) const noexcept {
    WatchdogActivity activity(WatchdogPhase::sd_read);
    if (!mounted()) return Error::missing;
    // FAT capacity can be cached even after removal.
    if (!batch_.step(monotonic_ms())) { permit_.revoke(); return Error::too_large; }
    if (!healthy()) return Error::io;
    const auto result=esp_vfs_fat_info(mount_path, &out.total, &out.free);
    if (!batch_.alive(monotonic_ms())) { permit_.revoke(); out={}; return Error::too_large; }
    return track(result == ESP_OK ? Error::none : Error::io);
}

} // namespace basalt::device
