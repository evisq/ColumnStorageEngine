#pragma once

#include <charconv>
#include <cstring>

#include "column/col_util.h"
#include "util/alias.h"
#include "util/assert.h"
#include "util/integral_compression.h"

template <typename T>
std::vector<char> SerializeInts(const VString &vals) {
    std::vector<T> data(vals.size());
    for (size_t i = 0; i < vals.size(); i++) {
        T v = 0;
        const char *begin = vals[i].data();
        const char *end = begin + vals[i].size();
        std::from_chars_result result = std::from_chars(begin, end, v);
        ASSERT_WITH_MESSAGE(result.ec == std::errc{} && result.ptr == end,
                            "Failed to parse integer: " + vals[i]);
        data[i] = v;
    }
    return isq_compress::SerializeIntegralVector(data);
}

std::vector<char> SerializeColumn(const VString &vals, ColType type);
