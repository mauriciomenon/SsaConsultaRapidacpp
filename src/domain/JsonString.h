// appendJsonString: one JSON string literal written as Python json.dumps writes it, shared by the
// import fingerprint, the event payloads and the derivation edges (parity with the Python app).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace ssa::domain {

    // Quote, backslash and control characters are escaped. With ensureAscii (ensure_ascii=True)
    // 0x7f and every non-ASCII character become \uXXXX, past U+FFFF as a UTF-16 surrogate pair;
    // without it (ensure_ascii=False) those bytes are copied as they are.
    inline void appendJsonString(std::string& out, const std::string_view text,
                                 const bool ensureAscii) {
        static constexpr std::string_view kHex = "0123456789abcdef";
        const auto escape = [&out](const std::uint32_t codePoint) {
            out += "\\u";
            for (int shift = 12; shift >= 0; shift -= 4) {
                out += kHex[(codePoint >> shift) & 0xFU];
            }
        };
        out += '"';
        for (std::size_t index = 0; index < text.size();) {
            const auto byte = static_cast<unsigned char>(text[index]);
            if (byte < 0x80U) {
                switch (byte) {
                case '"':
                    out += "\\\"";
                    break;
                case '\\':
                    out += "\\\\";
                    break;
                case '\n':
                    out += "\\n";
                    break;
                case '\r':
                    out += "\\r";
                    break;
                case '\t':
                    out += "\\t";
                    break;
                case '\b':
                    out += "\\b";
                    break;
                case '\f':
                    out += "\\f";
                    break;
                default:
                    if (byte < 0x20U || (ensureAscii && byte == 0x7FU)) {
                        escape(byte);
                    } else {
                        out += static_cast<char>(byte);
                    }
                }
                ++index;
                continue;
            }
            if (!ensureAscii) {
                out += text[index++];
                continue;
            }
            const std::size_t length = byte >= 0xF0U ? 4 : byte >= 0xE0U ? 3 : 2;
            std::uint32_t codePoint = byte & (length == 4 ? 0x07U : length == 3 ? 0x0FU : 0x1FU);
            for (std::size_t offset = 1; offset < length && index + offset < text.size();
                 ++offset) {
                codePoint =
                    (codePoint << 6) | (static_cast<unsigned char>(text[index + offset]) & 0x3FU);
            }
            if (codePoint > 0xFFFFU) {
                codePoint -= 0x10000U;
                escape(0xD800U | (codePoint >> 10));
                escape(0xDC00U | (codePoint & 0x3FFU));
            } else {
                escape(codePoint);
            }
            index += length;
        }
        out += '"';
    }

} // namespace ssa::domain
