#include "reader/serialize.h"

#include <bit>
#include <boost/unordered/unordered_flat_map.hpp>
#include <limits>

#include "util/bitpack.h"

namespace {

template <typename T>
void AppendPod(std::vector<char> &out, const T &value) {
    const char *data = reinterpret_cast<const char *>(&value);
    out.insert(out.end(), data, data + sizeof(value));
}

void AppendBytes(std::vector<char> &out, const char *data, size_t size) {
    out.insert(out.end(), data, data + size);
}

std::vector<char> SerializeStringsRaw(const VString &vals) {
    ASSERT_WITH_MESSAGE(vals.size() <= std::numeric_limits<ui32>::max(),
                        "Too many string values");

    std::vector<char> result;
    AppendPod(result, ui8{0});
    AppendPod(result, static_cast<ui32>(vals.size()));
    for (const std::string &value : vals) {
        ASSERT_WITH_MESSAGE(value.size() <= std::numeric_limits<ui32>::max(),
                            "String value is too large");
        AppendPod(result, static_cast<ui32>(value.size()));
        AppendBytes(result, value.data(), value.size());
    }
    return result;
}

std::vector<char> SerializeStringsDict(const VString &vals) {
    static constexpr ui64 kMaxDictSize = 8192;
    if (vals.empty()) {
        return {};
    }

    boost::unordered_flat_map<std::string, ui32> dict_index;
    std::vector<std::string> dict_values;
    std::vector<ui32> indices;
    indices.reserve(vals.size());
    for (const std::string &value : vals) {
        auto [it, inserted] =
            dict_index.emplace(value, static_cast<ui32>(dict_values.size()));
        if (inserted) {
            dict_values.push_back(value);
            if (dict_values.size() > kMaxDictSize) {
                return {};
            }
        }
        indices.push_back(it->second);
    }

    std::vector<char> result;
    AppendPod(result, ui8{1});
    AppendPod(result, static_cast<ui32>(dict_values.size()));
    for (const std::string &value : dict_values) {
        ASSERT_WITH_MESSAGE(value.size() <= std::numeric_limits<ui32>::max(),
                            "String value is too large");
        AppendPod(result, static_cast<ui32>(value.size()));
        AppendBytes(result, value.data(), value.size());
    }

    const ui8 bits = std::bit_width(static_cast<ui32>(dict_values.size() - 1));
    AppendPod(result, bits);
    std::vector<char> packed = isq_compress::BitPackUnsigned(indices, bits);
    result.insert(result.end(), packed.begin(), packed.end());
    return result;
}

std::vector<char> SerializeStringsCompressed(const VString &vals) {
    std::vector<char> raw = SerializeStringsRaw(vals);
    std::vector<char> dict = SerializeStringsDict(vals);
    return !dict.empty() && dict.size() < raw.size() ? std::move(dict)
                                                     : std::move(raw);
}

}

std::vector<char> SerializeColumn(const VString &vals, ColType type) {
    const size_t n = vals.size();
    switch (type) {
        case ColType::kInt8:
            return SerializeInts<i8>(vals);
        case ColType::kInt16:
            return SerializeInts<i16>(vals);
        case ColType::kInt32:
            return SerializeInts<i32>(vals);
        case ColType::kInt64:
            return SerializeInts<i64>(vals);
        case ColType::kDate: {
            std::vector<char> out(n * sizeof(IsqDate));
            for (size_t i = 0; i < n; i++) {
                IsqDate date{};
                const std::string &s = vals[i];
                if (s.size() >= 10) {
                    std::from_chars(s.data(), s.data() + 4, date.year);
                    std::from_chars(s.data() + 5, s.data() + 7, date.month);
                    std::from_chars(s.data() + 8, s.data() + 10, date.day);
                }
                std::memcpy(out.data() + i * sizeof(IsqDate), &date,
                            sizeof(IsqDate));
            }
            return out;
        }
        case ColType::kDatetime: {
            std::vector<char> out(n * sizeof(IsqDatetime));
            for (size_t i = 0; i < n; i++) {
                IsqDatetime datetime{};
                const std::string &s = vals[i];
                if (s.size() >= 10) {
                    std::from_chars(s.data(), s.data() + 4, datetime.year);
                    std::from_chars(s.data() + 5, s.data() + 7, datetime.month);
                    std::from_chars(s.data() + 8, s.data() + 10, datetime.day);
                }
                if (s.size() >= 19) {
                    std::from_chars(s.data() + 11, s.data() + 13,
                                    datetime.hour);
                    std::from_chars(s.data() + 14, s.data() + 16,
                                    datetime.minute);
                    std::from_chars(s.data() + 17, s.data() + 19,
                                    datetime.second);
                }
                std::memcpy(out.data() + i * sizeof(IsqDatetime), &datetime,
                            sizeof(IsqDatetime));
            }
            return out;
        }
        case ColType::kString:
            return SerializeStringsCompressed(vals);
    }
    return {};
}
