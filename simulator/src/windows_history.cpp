#include "windows_history.hpp"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cwchar>

namespace basalt::preview {
namespace {

bool missing(DWORD error) noexcept {
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}

bool regular(DWORD attributes) noexcept {
    return attributes != INVALID_FILE_ATTRIBUTES &&
           !(attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
}

bool directory(DWORD attributes) noexcept {
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) &&
           !(attributes & FILE_ATTRIBUTE_REPARSE_POINT);
}

} // namespace

HistoryStore::Read WindowsHistoryStore::read(Record &record) noexcept {
    record.fill(0);
    if (path_.empty()) return Read::io;
    try {
        const auto parent = path_.parent_path();
        const auto attributes = GetFileAttributesW(parent.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES) return missing(GetLastError()) ? Read::missing : Read::io;
        if (!directory(attributes)) return Read::invalid;
        const HANDLE file = CreateFileW(path_.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                                        nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (file == INVALID_HANDLE_VALUE) return missing(GetLastError()) ? Read::missing : Read::io;
        std::array<std::uint8_t, bytes + 1> material{};
        BY_HANDLE_FILE_INFORMATION info{};
        DWORD count = 0;
        const bool metadata = GetFileInformationByHandle(file, &info) != FALSE;
        const bool safe = metadata && regular(info.dwFileAttributes) && info.nNumberOfLinks == 1;
        const bool loaded = safe && ReadFile(file, material.data(), static_cast<DWORD>(material.size()),
                                             &count, nullptr);
        CloseHandle(file);
        if (!metadata || (safe && !loaded)) return Read::io;
        if (!safe || count != bytes) return Read::invalid;
        std::copy_n(material.begin(), bytes, record.begin());
        return Read::ready;
    } catch (...) {
        return Read::io;
    }
}

bool WindowsHistoryStore::write(const Record &record) noexcept {
    if (path_.empty()) return false;
    try {
        const auto parent = path_.parent_path();
        std::error_code error;
        std::filesystem::create_directories(parent, error);
        if (error || !directory(GetFileAttributesW(parent.c_str()))) return false;
        const auto existing = GetFileAttributesW(path_.c_str());
        if (existing == INVALID_FILE_ATTRIBUTES ? !missing(GetLastError()) : !regular(existing))
            return false;

        // Exclusive, same-directory staging. A failed write must never remove another file.
        static std::atomic<unsigned> sequence{0};
        auto temporary = path_;
        wchar_t suffix[72]{};
        if (std::swprintf(suffix, std::size(suffix), L".tmp-%lu-%llu-%u",
                          GetCurrentProcessId(), GetTickCount64(),
                          sequence.fetch_add(1, std::memory_order_relaxed)) <= 0) return false;
        temporary += suffix;
        const HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        DWORD count = 0;
        const bool written = WriteFile(file, record.data(), static_cast<DWORD>(record.size()),
                                       &count, nullptr) && count == record.size() && FlushFileBuffers(file);
        const bool closed = CloseHandle(file) != FALSE;
        if (written && closed && MoveFileExW(temporary.c_str(), path_.c_str(),
                                             MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return true;
        DeleteFileW(temporary.c_str());
        return false;
    } catch (...) {
        return false;
    }
}

bool WindowsHistoryStore::erase() noexcept {
    if (path_.empty()) return false;
    try {
        const auto parent = GetFileAttributesW(path_.parent_path().c_str());
        if (parent == INVALID_FILE_ATTRIBUTES) return missing(GetLastError());
        if (!directory(parent)) return false;
        const auto attributes = GetFileAttributesW(path_.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES) return missing(GetLastError());
        return regular(attributes) && (DeleteFileW(path_.c_str()) || missing(GetLastError()));
    } catch (...) {
        return false;
    }
}

} // namespace basalt::preview
