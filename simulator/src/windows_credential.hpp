#pragma once

#include <array>
#include <filesystem>
#include <string_view>

namespace basalt::preview {

struct Credential {
    std::array<unsigned char, 16> salt{};
    std::array<unsigned char, 32> verifier{};
    bool valid = false;
};

enum class CredentialStatus { ready, missing, invalid };

std::filesystem::path credential_path();
CredentialStatus load_credential(const std::filesystem::path &path,
                                 Credential &credential) noexcept;
bool create_credential(std::u16string_view password, Credential &credential) noexcept;
bool save_credential(const std::filesystem::path &path, const Credential &credential, bool replace);
bool verify_credential(const void *credential, std::u16string_view password) noexcept;

} // namespace basalt::preview
