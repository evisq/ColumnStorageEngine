#pragma once

#include "aggr/aggr.h"

template <typename T>
class AggrAvg : public Aggr {
public:
    void Update(const ColPtr& col, const Column<ui8>& mask) override {
        const Column<T>* col_ref = static_cast<const Column<T>*>(col.get());
        for (ui64 i = 0; i < mask.Size(); ++i) {
            if (mask.At(i)) {
                sum_ += col_ref->At(i);
                ++count_;
            }
        }
    }

    void UpdateRow(ColPtr col, ui64 row) override {
        sum_ += static_cast<const Column<T>*>(col.get())->At(row);
        ++count_;
    }

    void ResizeGroups(ui64 group_count) override {
        group_sums_.resize(group_count);
        group_counts_.resize(group_count);
    }

    void UpdateRowGrouped(const ColPtr& col, ui64 row, ui64 group_id) override {
        group_sums_[group_id] +=
            static_cast<const Column<T>*>(col.get())->At(row);
        ++group_counts_[group_id];
    }

    AggrPtr Clone() const override { return std::make_shared<AggrAvg<T>>(); }

    ColPtr Result() override {
        if (!count_) {
            return std::make_shared<Column<i64>>(std::vector<i64>{0});
        }
        return std::make_shared<Column<i64>>(
            std::vector<i64>{static_cast<i64>(sum_ / count_)});
    }

    ColPtr GroupedResult(ui64 group_count) override {
        std::vector<i64> result(group_count);
        for (ui64 i = 0; i < group_count; ++i) {
            result[i] =
                group_counts_[i] == 0
                    ? 0
                    : static_cast<i64>(group_sums_[i] / group_counts_[i]);
        }
        group_sums_.clear();
        group_counts_.clear();
        return std::make_shared<Column<i64>>(std::move(result));
    }

private:
    __int128_t sum_ = 0;
    __int128_t count_ = 0;
    std::vector<__int128_t> group_sums_;
    std::vector<__int128_t> group_counts_;
};
