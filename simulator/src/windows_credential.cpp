#include "windows_credential.hpp"
#include "basalt/lock_flow.hpp"

#include <windows.h>

#include <bcrypt.h>
#include <shlobj.h>

#include <algorithm>
#include <memory>

namespace basalt::preview {
namespace {

constexpr std::array<unsigned char, 8> version{'B', 'A', 'S', 'A', 'L', 'T', 1, 0};
constexpr ULONGLONG iterations = 600000;
using Record = std::array<unsigned char, version.size() + 16 + 32>;

bool derive(std::u16string_view password, std::array<unsigned char, 16> salt,
            std::array<unsigned char, 32> &output) noexcept {
    if (password.empty() || password.size() > LockInput::capacity) {
        return false;
    }
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr,
                                    BCRYPT_ALG_HANDLE_HMAC_FLAG) < 0) {
        return false;
    }
    const auto status = BCryptDeriveKeyPBKDF2(
        algorithm, reinterpret_cast<PUCHAR>(const_cast<char16_t *>(password.data())),
        static_cast<ULONG>(password.size() * sizeof(char16_t)), salt.data(),
        static_cast<ULONG>(salt.size()), iterations, output.data(),
        static_cast<ULONG>(output.size()), 0);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    return status >= 0;
}

} // namespace

std::filesystem::path credential_path() {
    PWSTR local = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local))) {
        return {};
    }
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> owned(local, CoTaskMemFree);
    return std::filesystem::path(owned.get()) / L"BasaltOS" / L"preview-credential.bin";
}

CredentialStatus load_credential(const std::filesystem::path &path,
                                 Credential &credential) noexcept {
    credential = {};
    if (path.empty()) {
        return CredentialStatus::invalid;
    }
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                                    nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        const DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND
                   ? CredentialStatus::missing
                   : CredentialStatus::invalid;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    std::array<unsigned char, Record{}.size() + 1> bytes{};
    DWORD count = 0;
    const bool read =
        GetFileInformationByHandle(file, &info) &&
        !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) &&
        ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &count, nullptr);
    CloseHandle(file);
    if (!read || count != Record{}.size() ||
        !std::equal(version.begin(), version.end(), bytes.begin())) {
        return CredentialStatus::invalid;
    }
    const auto payload = bytes.begin() + version.size();
    std::copy_n(payload, credential.salt.size(), credential.salt.begin());
    std::copy_n(payload + credential.salt.size(), credential.verifier.size(),
                credential.verifier.begin());
    credential.valid = true;
    return CredentialStatus::ready;
}

bool create_credential(std::u16string_view password, Credential &credential) noexcept {
    credential = {};
    credential.valid =
        BCryptGenRandom(nullptr, credential.salt.data(), static_cast<ULONG>(credential.salt.size()),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) >= 0 &&
        derive(password, credential.salt, credential.verifier);
    return credential.valid;
}

bool save_credential(const std::filesystem::path &path, const Credential &credential,
                     bool replace) {
    if (!credential.valid || path.empty()) {
        return false;
    }
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) {
        return false;
    }
    const DWORD attributes = GetFileAttributesW(path.parent_path().c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
        return false;
    }
    auto temporary = path;
    constexpr wchar_t hex[] = L"0123456789abcdef";
    temporary += L".tmp-";
    for (const auto byte : credential.salt) {
        temporary += hex[byte >> 4];
        temporary += hex[byte & 15];
    }
    const HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    Record bytes{};
    const auto payload = std::copy(version.begin(), version.end(), bytes.begin());
    const auto verifier = std::copy(credential.salt.begin(), credential.salt.end(), payload);
    std::copy(credential.verifier.begin(), credential.verifier.end(), verifier);
    DWORD count = 0;
    const bool written =
        WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &count, nullptr) &&
        count == bytes.size() && FlushFileBuffers(file);
    CloseHandle(file);
    const DWORD flags = MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0);
    if (written && MoveFileExW(temporary.c_str(), path.c_str(), flags)) {
        return true;
    }
    DeleteFileW(temporary.c_str());
    return false;
}

bool verify_credential(const void *context, std::u16string_view password) noexcept {
    const auto *credential = static_cast<const Credential *>(context);
    std::array<unsigned char, 32> derived{};
    const bool derived_ok =
        credential && credential->valid && derive(password, credential->salt, derived);
    volatile unsigned int difference = 0;
    if (derived_ok) {
        for (std::size_t index = 0; index < derived.size(); ++index) {
            difference = difference | (derived[index] ^ credential->verifier[index]);
        }
    }
    SecureZeroMemory(derived.data(), derived.size());
    return derived_ok && difference == 0;
}

} // namespace basalt::preview
