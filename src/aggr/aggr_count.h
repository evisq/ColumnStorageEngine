#pragma once

#include "aggr/aggr.h"

class AggrCount : public Aggr {
public:
    void Update(const ColPtr&, const Column<ui8>& mask) override {
        for (ui64 i = 0; i < mask.Size(); ++i) {
            count_ += mask.At(i);
        }
    }

    void UpdateRow(ColPtr, ui64) override { ++count_; }

    void ResizeGroups(ui64 group_count) override {
        group_counts_.resize(group_count);
    }

    void UpdateRowGrouped(const ColPtr&, ui64, ui64 group_id) override {
        ++group_counts_[group_id];
    }

    AggrPtr Clone() const override { return std::make_shared<AggrCount>(); }

    ColPtr Result() override {
        return std::make_shared<Column<i64>>(
            std::vector<i64>{static_cast<i64>(count_)});
    }

    ColPtr GroupedResult(ui64 group_count) override {
        std::vector<i64> result(group_count);
        for (ui64 i = 0; i < group_count; ++i) {
            result[i] = static_cast<i64>(group_counts_[i]);
        }
        group_counts_.clear();
        return std::make_shared<Column<i64>>(std::move(result));
    }

private:
    ui64 count_ = 0;
    std::vector<ui64> group_counts_;
};
