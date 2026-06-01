#pragma once

#include <bit>
#include <concepts>
#include <type_traits>
#include <vector>

#include "util/alias.h"
#include "util/assert.h"
#include "util/bitpack.h"

namespace isq_compress {

template <std::integral T>
using Unsigned = std::make_unsigned_t<T>;

template <std::integral T>
Unsigned<T> ZigZagEncode(T value) {
    static_assert(!std::same_as<T, bool>);
    using U = Unsigned<T>;
    if constexpr (std::signed_integral<T>) {
        const U unsigned_value = static_cast<U>(value);
        const U sign_mask = value < 0 ? ~U{0} : U{0};
        return (unsigned_value << 1) ^ sign_mask;
    } else {
        return value;
    }
}

template <std::integral T>
T ZigZagDecode(Unsigned<T> encoded) {
    static_assert(!std::same_as<T, bool>);
    using U = Unsigned<T>;
    if constexpr (std::signed_integral<T>) {
        const U mask = U{} - (encoded & U{1});
        const U value = (encoded >> 1) ^ mask;
        return static_cast<T>(value);
    } else {
        return encoded;
    }
}

template <std::integral T>
std::vector<char> SerializeIntegralVector(const std::vector<T>& values) {
    static_assert(!std::same_as<T, bool>);
    using U = Unsigned<T>;

    std::vector<U> encoded;
    encoded.reserve(values.size());
    U max_value = 0;
    for (T value : values) {
        const U current = ZigZagEncode(value);
        encoded.push_back(current);
        if (current > max_value) {
            max_value = current;
        }
    }

    const ui8 bits = std::bit_width(max_value);
    std::vector<char> result = {static_cast<char>(bits)};
    std::vector<char> packed = BitPackUnsigned(encoded, bits);
    result.insert(result.end(), packed.begin(), packed.end());
    return result;
}

template <std::integral T>
std::vector<T> DeserializeIntegralVector(const char* src, ui64 byte_size) {
    static_assert(!std::same_as<T, bool>);
    using U = Unsigned<T>;

    ASSERT_WITH_MESSAGE(byte_size >= sizeof(ui8),
                        "Compressed integral data is too small");
    const ui8 bits = static_cast<ui8>(src[0]);
    std::vector<U> encoded =
        BitUnpackUnsigned<U>(src + sizeof(ui8), byte_size - sizeof(ui8), bits);

    std::vector<T> result;
    result.reserve(encoded.size());
    for (U value : encoded) {
        result.push_back(ZigZagDecode<T>(value));
    }
    return result;
}

}
