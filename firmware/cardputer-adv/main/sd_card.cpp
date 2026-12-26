#include "sd_card.hpp"

#include "driver/sdspi_host.h"
#include "esp_vfs_fat.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <limits>
#include <sys/stat.h>

namespace basalt::device {
namespace {
constexpr spi_host_device_t host_id = SPI2_HOST;
constexpr char mount_path[] = "/sd";
using Error = Card::Error;

Error io_error() noexcept {
    if (errno == ENOENT) return Error::absent;
    if (errno == ENOTDIR) return Error::not_directory;
    return Error::io;
}
} // namespace

esp_err_t SdCard::mount() noexcept {
    if (ejected_) return ESP_ERR_INVALID_STATE;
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
    }
    return err;
}

void SdCard::unmount() noexcept {
    lease_.release([&] {
        if (esp_vfs_fat_sdcard_unmount(mount_path, card_) != ESP_OK) return false;
        card_ = nullptr;
        return true;
    }, [] { return spi_bus_free(host_id) == ESP_OK; });
}

Card::StorageState SdCard::storage_state() const noexcept {
    using State = Card::StorageState;
    if (ejected_) return lease_.pending() ? State::cleanup_pending : State::ejected;
    return mounted() ? State::mounted : State::unavailable;
}

Error SdCard::eject() noexcept {
    ejected_ = true;
    ++control_revision_;
    unmount();
    return lease_.pending() ? Error::io : Error::none;
}

Error SdCard::reconnect() noexcept {
    // Never claim a successful eject while a child or bus is still owned.
    if (ejected_ && lease_.pending()) return Error::io;
    ejected_ = false;
    ++control_revision_;
    return mount() == ESP_OK ? Error::none : Error::io;
}

Error SdCard::stat(const char *path, Card::Info &info) const noexcept {
    if (!mounted()) return Error::missing;
    struct stat value{};
    if (io_fault_) return Error::io;
    if (::stat(path, &value) != 0) return track(io_error());
    if (!S_ISDIR(value.st_mode) && !S_ISREG(value.st_mode)) return Error::invalid;
    const bool directory = S_ISDIR(value.st_mode) != 0;
    if (!directory && value.st_size < 0) return Error::too_large;
    info = {directory, directory ? 0u : static_cast<std::uint64_t>(value.st_size)};
    return Error::none;
}

Error SdCard::list(const char *path, Card::Visit visit, void *ctx) const noexcept {
    if (!mounted()) return Error::missing;
    if (io_fault_) return Error::io;
    DIR *dir = opendir(path);
    if (!dir) return track(io_error());
    Error result = Error::none;
    const auto base = std::strlen(path);
    while (true) {
        errno = 0;
        const auto *entry = readdir(dir);
        if (!entry) {
            if (errno) result = io_error();
            break;
        }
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
    closedir(dir);
    return track(result);
}

Error SdCard::read(const char *path, std::uint64_t offset, char *out, std::size_t capacity,
                   std::size_t &size) const noexcept {
    size = 0;
    if (!mounted()) return Error::missing;
    if (offset > static_cast<std::uint64_t>(std::numeric_limits<long>::max())) return Error::too_large;
    if (io_fault_) return Error::io;
    auto *file = std::fopen(path, "rb");
    if (!file) return track(io_error());
    Error result = Error::none;
    if (std::fseek(file, static_cast<long>(offset), SEEK_SET) != 0) result = io_error();
    else {
        size = std::fread(out, 1, capacity, file);
        if (std::ferror(file)) result = Error::io;
    }
    std::fclose(file);
    if (result != Error::none) size = 0;
    return track(result);
}

Error SdCard::space(Card::Space &out) const noexcept {
    if (!mounted()) return Error::missing;
    // FAT capacity can be cached even after removal.
    if (sdmmc_get_status(card_) != ESP_OK) return Error::io;
    return esp_vfs_fat_info(mount_path, &out.total, &out.free) == ESP_OK ? Error::none : Error::io;
}

} // namespace basalt::device
