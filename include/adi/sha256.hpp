#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace adi {

class Sha256 {
public:
    Sha256() noexcept;

    void update(const std::uint8_t* data, std::size_t len) noexcept;
    void update(std::string_view text) noexcept;
    [[nodiscard]] std::array<std::uint8_t, 32> digest() noexcept;
    [[nodiscard]] std::string hex_digest() noexcept;

    [[nodiscard]] static std::string hash_hex(std::string_view text);

private:
    void transform(const std::uint8_t block[64]) noexcept;

    std::array<std::uint32_t, 8> state_{};
    std::array<std::uint8_t, 64> buffer_{};
    std::uint64_t bit_len_{0};
    std::size_t buffer_len_{0};
};

}  // namespace adi
