#include "wolf.hpp"

#include <stdexcept>

namespace wolf {
namespace {
ByteDecoder text_decoder;

bool valid_utf8(std::span<const std::uint8_t> bytes) {
    for (size_t i = 0; i < bytes.size();) {
        const auto first = bytes[i++];
        if (first < 0x80) continue;
        if (first < 0xc2 || first > 0xf4) return false;
        const size_t count = first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
        if (bytes.size() - i < count) return false;
        const auto second = bytes[i];
        if ((first == 0xe0 && second < 0xa0) || (first == 0xed && second >= 0xa0) ||
            (first == 0xf0 && second < 0x90) || (first == 0xf4 && second >= 0x90))
            return false;
        for (size_t j = 0; j < count; ++j)
            if ((bytes[i++] & 0xc0) != 0x80) return false;
    }
    return true;
}
} // namespace

void set_text_decoder(ByteDecoder decoder) {
    text_decoder = std::move(decoder);
}

std::string decode_text(std::span<const std::uint8_t> bytes) {
    if (valid_utf8(bytes))
        return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    if (text_decoder) return text_decoder(bytes);
    throw std::runtime_error("Invalid UTF-8");
}
} // namespace wolf
