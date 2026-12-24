// UTF-8 text measured in characters: how many it has and how many bytes a cut keeps without
// splitting one. Domain layer, no Qt.
#pragma once

#include <algorithm>
#include <cstddef>
#include <string_view>

namespace ssa::domain {

    // A byte that continues the character before it: 10xxxxxx.
    [[nodiscard]] constexpr bool isUtf8Continuation(const char byte) noexcept {
        return (static_cast<unsigned char>(byte) & 0xC0U) == 0x80U;
    }

    [[nodiscard]] constexpr std::size_t utf8CharacterCount(const std::string_view text) noexcept {
        return text.size() -
               static_cast<std::size_t>(std::ranges::count_if(text, isUtf8Continuation));
    }

    // Bytes of the longest start of text, up to maximumBytes, that ends between two characters.
    [[nodiscard]] constexpr std::size_t utf8PrefixLength(const std::string_view text,
                                                         const std::size_t maximumBytes) noexcept {
        auto length = (std::min)(text.size(), maximumBytes);
        while (length > 0 && length < text.size() && isUtf8Continuation(text[length])) {
            --length;
        }
        return length;
    }

} // namespace ssa::domain
