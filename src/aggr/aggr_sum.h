#pragma once

#include "aggr/aggr.h"

template <typename T>
class AggrSum : public Aggr {
public:
    void Update(const ColPtr& col, const Column<ui8>& mask) override {
        const Column<T>* col_ref = static_cast<const Column<T>*>(col.get());
        for (ui64 i = 0; i < mask.Size(); ++i) {
            sum_ += mask.At(i) * col_ref->At(i);
        }
    }

    void UpdateRow(ColPtr col, ui64 row) override {
        sum_ += static_cast<const Column<T>*>(col.get())->At(row);
    }

    void ResizeGroups(ui64 group_count) override {
        group_sums_.resize(group_count);
    }

    void UpdateRowGrouped(const ColPtr& col, ui64 row, ui64 group_id) override {
        group_sums_[group_id] +=
            static_cast<const Column<T>*>(col.get())->At(row);
    }

    AggrPtr Clone() const override { return std::make_shared<AggrSum<T>>(); }

    ColPtr Result() override {
        return std::make_shared<Column<i64>>(
            std::vector<i64>{static_cast<i64>(sum_)});
    }

    ColPtr GroupedResult(ui64 group_count) override {
        std::vector<i64> result(group_count);
        for (ui64 i = 0; i < group_count; ++i) {
            result[i] = static_cast<i64>(group_sums_[i]);
        }
        group_sums_.clear();
        return std::make_shared<Column<i64>>(std::move(result));
    }

private:
    i64 sum_ = 0;
    std::vector<i64> group_sums_;
};
