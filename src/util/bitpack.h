#pragma once

#include <concepts>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>

#include "util/alias.h"
#include "util/assert.h"

namespace isq_compress {

template <typename U>
concept UnsignedIntegral = std::unsigned_integral<U> && !std::same_as<U, bool>;

template <UnsignedIntegral U>
std::vector<char> BitPackUnsigned(const std::vector<U>& values, ui8 bits) {
    static_assert(sizeof(U) <= sizeof(ui64));
    ASSERT_WITH_MESSAGE(bits <= std::numeric_limits<U>::digits,
                        "Packed value bit width is too large");
    ASSERT_WITH_MESSAGE(
        !bits || values.size() <= (std::numeric_limits<ui64>::max() - 7) / bits,
        "Packed data is too large");

    const ui64 payload_bits = static_cast<ui64>(values.size()) * bits;
    const ui64 payload_size = (payload_bits + 7) / 8;
    ASSERT_WITH_MESSAGE(
        payload_size <= std::vector<char>().max_size() - sizeof(ui64),
        "Packed data is too large");

    std::vector<ui64> words((payload_size + sizeof(ui64) - 1) / sizeof(ui64),
                            0);
    const ui64 mask =
        bits == 64 ? std::numeric_limits<ui64>::max() : (ui64{1} << bits) - 1;
    for (ui64 i = 0; i < values.size(); ++i) {
        const ui64 value = static_cast<ui64>(values[i]);
        ASSERT_WITH_MESSAGE((value & mask) == value,
                            "Value does not fit into packed bit width");
        if (!bits) {
            continue;
        }
        const ui64 bit_pos = i * bits;
        const ui64 word_idx = bit_pos / 64;
        const ui8 shift = bit_pos % 64;
        words[word_idx] |= value << shift;
        if (shift && bits > 64 - shift) {
            words[word_idx + 1] |= value >> (64 - shift);
        }
    }

    std::vector<char> result(sizeof(ui64) + payload_size);
    const ui64 count = values.size();
    std::memcpy(result.data(), &count, sizeof(count));
    if (payload_size) {
        std::memcpy(result.data() + sizeof(count), words.data(), payload_size);
    }
    return result;
}

template <UnsignedIntegral U>
std::vector<U> BitUnpackUnsigned(const char* src, ui64 byte_size, ui8 bits) {
    static_assert(sizeof(U) <= sizeof(ui64));
    ASSERT_WITH_MESSAGE(byte_size >= sizeof(ui64), "Packed data is too small");
    ASSERT_WITH_MESSAGE(bits <= std::numeric_limits<U>::digits,
                        "Packed value bit width is too large");

    ui64 count = 0;
    std::memcpy(&count, src, sizeof(count));
    ASSERT_WITH_MESSAGE(
        !bits || count <= (std::numeric_limits<ui64>::max() - 7) / bits,
        "Packed data is too large");
    const ui64 payload_bits = count * bits;
    const ui64 payload_size = (payload_bits + 7) / 8;
    ASSERT_WITH_MESSAGE(byte_size == sizeof(ui64) + payload_size,
                        "Wrong packed data size");
    ASSERT_WITH_MESSAGE(count <= std::vector<U>().max_size(),
                        "Too many packed values");

    std::vector<ui64> words((payload_size + sizeof(ui64) - 1) / sizeof(ui64),
                            0);
    if (payload_size) {
        std::memcpy(words.data(), src + sizeof(ui64), payload_size);
    }

    std::vector<U> result(count, 0);
    if (!bits) {
        return result;
    }

    const ui64 mask =
        bits == 64 ? std::numeric_limits<ui64>::max() : (ui64{1} << bits) - 1;
    for (ui64 i = 0; i < count; ++i) {
        const ui64 bit_pos = i * bits;
        const ui64 word_idx = bit_pos / 64;
        const ui8 shift = bit_pos % 64;
        ui64 value = words[word_idx] >> shift;
        if (shift && bits > 64 - shift) {
            value |= words[word_idx + 1] << (64 - shift);
        }
        result[i] = static_cast<U>(value & mask);
    }
    return result;
}

}
