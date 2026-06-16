#pragma once

#include <string>
#include <unordered_set>

#include "aggr/aggr.h"
#include "column/column_string.h"

template <typename T>
class AggrCountDistinct : public Aggr {
public:
    void Update(const ColPtr& col, const Column<ui8>& mask) override {
        const Column<T>* c = static_cast<const Column<T>*>(col.get());
        for (ui64 i = 0; i < mask.Size(); ++i) {
            if (mask.At(i)) {
                seen_.insert(c->At(i));
            }
        }
    }

    void UpdateRow(ColPtr col, ui64 row) override {
        seen_.insert(static_cast<const Column<T>*>(col.get())->At(row));
    }

    void ResizeGroups(ui64 group_count) override {
        group_seen_.resize(group_count);
    }

    void UpdateRowGrouped(const ColPtr& col, ui64 row, ui64 group_id) override {
        group_seen_[group_id].insert(
            static_cast<const Column<T>*>(col.get())->At(row));
    }

    AggrPtr Clone() const override {
        return std::make_shared<AggrCountDistinct<T>>();
    }

    ColPtr Result() override {
        return std::make_shared<Column<i64>>(
            std::vector<i64>{static_cast<i64>(seen_.size())});
    }

    ColPtr GroupedResult(ui64 group_count) override {
        std::vector<i64> result(group_count);
        for (ui64 i = 0; i < group_count; ++i) {
            result[i] = static_cast<i64>(group_seen_[i].size());
        }
        group_seen_.clear();
        return std::make_shared<Column<i64>>(std::move(result));
    }

private:
    std::unordered_set<T> seen_;
    std::vector<std::unordered_set<T>> group_seen_;
};

class AggrCountDistinctString : public Aggr {
public:
    void Update(const ColPtr& col, const Column<ui8>& mask) override {
        const ColumnString* c = static_cast<const ColumnString*>(col.get());
        for (ui64 i = 0; i < mask.Size(); ++i) {
            if (mask.At(i)) {
                seen_.emplace(c->At(i));
            }
        }
    }

    void UpdateRow(ColPtr col, ui64 row) override {
        std::string_view sv =
            static_cast<const ColumnString*>(col.get())->At(row);
        seen_.emplace(sv);
    }

    void ResizeGroups(ui64 group_count) override {
        group_seen_.resize(group_count);
    }

    void UpdateRowGrouped(const ColPtr& col, ui64 row, ui64 group_id) override {
        std::string_view sv =
            static_cast<const ColumnString*>(col.get())->At(row);
        group_seen_[group_id].emplace(sv);
    }

    AggrPtr Clone() const override {
        return std::make_shared<AggrCountDistinctString>();
    }

    ColPtr Result() override {
        return std::make_shared<Column<i64>>(
            std::vector<i64>{static_cast<i64>(seen_.size())});
    }

    ColPtr GroupedResult(ui64 group_count) override {
        std::vector<i64> result(group_count);
        for (ui64 i = 0; i < group_count; ++i) {
            result[i] = static_cast<i64>(group_seen_[i].size());
        }
        group_seen_.clear();
        return std::make_shared<Column<i64>>(std::move(result));
    }

private:
    std::unordered_set<std::string> seen_;
    std::vector<std::unordered_set<std::string>> group_seen_;
};
