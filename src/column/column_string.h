#pragma once

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "column/column.h"
#include "util/assert.h"
#include "util/bitpack.h"

class ColumnString : public ColumnBase {
public:
    ColumnString() : offsets_{0} {}
    ColumnString(std::vector<char> data, std::vector<ui64> offsets)
        : data_(std::move(data)), offsets_(std::move(offsets)) {
        ASSERT_WITH_MESSAGE(!offsets_.empty(),
                            "Offsets must have at least 1 element");
        ASSERT_WITH_MESSAGE(offsets_.front() == 0,
                            "Offsets must start with zero");
        ASSERT_WITH_MESSAGE(std::is_sorted(offsets_.begin(), offsets_.end()),
                            "Offsets must be sorted");
        ASSERT_WITH_MESSAGE(offsets_.back() == data_.size(),
                            "Offsets do not match string data size");
    }
    ColType GetType() const override { return ColType::kString; }

    ui64 Size() const override { return offsets_.size() - 1; }

    std::string_view At(ui64 i) const {
        ASSERT_WITH_MESSAGE(i < Size(),
                            "The row index is outside the column size");
        const ui64 offset = offsets_[i];
        const ui64 size = offsets_[i + 1] - offset;
        return {size == 0 ? "" : data_.data() + offset, size};
    }

    static ColPtr FromBytes(const char* src, ui64 byte_size, ui64 num_rows) {
        const ui64 off_bytes = (num_rows + 1) * sizeof(ui64);
        ASSERT_WITH_MESSAGE(off_bytes <= byte_size, "Byte_size is too small");
        const ui64 data_size = byte_size - off_bytes;
        std::vector<char> data(src, src + data_size);
        std::vector<ui64> offsets(num_rows + 1);
        std::memcpy(offsets.data(), src + data_size, off_bytes);
        return std::make_shared<ColumnString>(std::move(data),
                                              std::move(offsets));
    }

    static ColPtr FromCompressedBytes(const char* src, ui64 byte_size,
                                      ui64 num_rows) {
        const char* ptr = src;
        const char* end = src + byte_size;
        const ui8 mode = ReadPod<ui8>(ptr, end);

        std::vector<char> data;
        std::vector<ui64> offsets;
        offsets.reserve(num_rows + 1);
        offsets.push_back(0);
        if (mode == 0) {
            const ui32 row_count = ReadPod<ui32>(ptr, end);
            ASSERT_WITH_MESSAGE(row_count == num_rows,
                                "Wrong decompressed row count");
            for (ui32 i = 0; i < row_count; ++i) {
                const std::string value = ReadString(ptr, end);
                data.insert(data.end(), value.begin(), value.end());
                offsets.push_back(data.size());
            }
            ASSERT_WITH_MESSAGE(ptr == end,
                                "Raw string data has trailing bytes");
        } else if (mode == 1) {
            const ui32 dict_count = ReadPod<ui32>(ptr, end);
            ASSERT_WITH_MESSAGE(dict_count > 0, "String dictionary is empty");
            ASSERT_WITH_MESSAGE(dict_count <= 8192,
                                "String dictionary is too large");
            std::vector<std::string> dict;
            dict.reserve(dict_count);
            for (ui32 i = 0; i < dict_count; ++i) {
                dict.push_back(ReadString(ptr, end));
            }
            const ui8 bits = ReadPod<ui8>(ptr, end);
            std::vector<ui32> indices = isq_compress::BitUnpackUnsigned<ui32>(
                ptr, static_cast<ui64>(end - ptr), bits);
            ASSERT_WITH_MESSAGE(indices.size() == num_rows,
                                "Wrong decompressed row count");
            for (ui32 index : indices) {
                ASSERT_WITH_MESSAGE(index < dict.size(),
                                    "String dictionary index is too large");
                const std::string& value = dict[index];
                data.insert(data.end(), value.begin(), value.end());
                offsets.push_back(data.size());
            }
        } else {
            SEND_MESSAGE("Unknown compressed string mode");
        }
        return std::make_shared<ColumnString>(std::move(data),
                                              std::move(offsets));
    }

private:
    template <typename T>
    static T ReadPod(const char*& ptr, const char* end) {
        ASSERT_WITH_MESSAGE(end - ptr >= static_cast<ptrdiff_t>(sizeof(T)),
                            "Compressed string data is too small");
        T value;
        std::memcpy(&value, ptr, sizeof(value));
        ptr += sizeof(value);
        return value;
    }

    static std::string ReadString(const char*& ptr, const char* end) {
        const ui32 size = ReadPod<ui32>(ptr, end);
        ASSERT_WITH_MESSAGE(end - ptr >= static_cast<ptrdiff_t>(size),
                            "Compressed string data is too small");
        std::string value(ptr, ptr + size);
        ptr += size;
        return value;
    }

    std::vector<char> data_;
    std::vector<ui64> offsets_;
};
