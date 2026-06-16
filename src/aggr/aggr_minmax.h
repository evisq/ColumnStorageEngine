#pragma once

#include <string>
#include <string_view>

#include "aggr/aggr.h"
#include "column/column_string.h"

template <typename T>
class AggrMin : public Aggr {
public:
    void Update(const ColPtr& col, const Column<ui8>& mask) override {
        const Column<T>* col_ref = static_cast<const Column<T>*>(col.get());
        for (ui64 i = 0; i < mask.Size(); ++i) {
            if (mask.At(i) && (first_ || col_ref->At(i) < min_)) {
                min_ = col_ref->At(i);
                first_ = false;
            }
        }
    }

    void UpdateRow(ColPtr col, ui64 row) override {
        T v = static_cast<const Column<T>*>(col.get())->At(row);
        if (first_ || v < min_) {
            min_ = v;
            first_ = false;
        }
    }

    void ResizeGroups(ui64 group_count) override {
        group_mins_.resize(group_count);
        group_first_.resize(group_count, true);
    }

    void UpdateRowGrouped(const ColPtr& col, ui64 row, ui64 group_id) override {
        T v = static_cast<const Column<T>*>(col.get())->At(row);
        if (group_first_[group_id] || v < group_mins_[group_id]) {
            group_mins_[group_id] = v;
            group_first_[group_id] = false;
        }
    }

    AggrPtr Clone() const override { return std::make_shared<AggrMin<T>>(); }

    ColPtr Result() override {
        return std::make_shared<Column<T>>(std::vector<T>{min_});
    }

    ColPtr GroupedResult(ui64 group_count) override {
        std::vector<T> result(group_count);
        for (ui64 i = 0; i < group_count; ++i) {
            result[i] = group_mins_[i];
        }
        group_mins_.clear();
        group_first_.clear();
        return std::make_shared<Column<T>>(std::move(result));
    }

private:
    T min_{};
    bool first_ = true;
    std::vector<T> group_mins_;
    std::vector<bool> group_first_;
};

template <typename T>
class AggrMax : public Aggr {
public:
    void Update(const ColPtr& col, const Column<ui8>& mask) override {
        const Column<T>* col_ref = static_cast<const Column<T>*>(col.get());
        for (ui64 i = 0; i < mask.Size(); ++i) {
            if (mask.At(i) && (first_ || col_ref->At(i) > max_)) {
                max_ = col_ref->At(i);
                first_ = false;
            }
        }
    }

    void UpdateRow(ColPtr col, ui64 row) override {
        T v = static_cast<const Column<T>*>(col.get())->At(row);
        if (first_ || v > max_) {
            max_ = v;
            first_ = false;
        }
    }

    void ResizeGroups(ui64 group_count) override {
        group_maxs_.resize(group_count);
        group_first_.resize(group_count, true);
    }

    void UpdateRowGrouped(const ColPtr& col, ui64 row, ui64 group_id) override {
        T v = static_cast<const Column<T>*>(col.get())->At(row);
        if (group_first_[group_id] || v > group_maxs_[group_id]) {
            group_maxs_[group_id] = v;
            group_first_[group_id] = false;
        }
    }

    AggrPtr Clone() const override { return std::make_shared<AggrMax<T>>(); }

    ColPtr Result() override {
        return std::make_shared<Column<T>>(std::vector<T>{max_});
    }

    ColPtr GroupedResult(ui64 group_count) override {
        std::vector<T> result(group_count);
        for (ui64 i = 0; i < group_count; ++i) {
            result[i] = group_maxs_[i];
        }
        group_maxs_.clear();
        group_first_.clear();
        return std::make_shared<Column<T>>(std::move(result));
    }

private:
    T max_{};
    bool first_ = true;
    std::vector<T> group_maxs_;
    std::vector<bool> group_first_;
};

class AggrMinString : public Aggr {
public:
    void Update(const ColPtr& col, const Column<ui8>& mask) override {
        const ColumnString* c = static_cast<const ColumnString*>(col.get());
        for (ui64 i = 0; i < mask.Size(); ++i) {
            if (!mask.At(i)) {
                continue;
            }
            std::string_view sv = c->At(i);
            if (first_ || sv < min_) {
                min_ = sv;
                first_ = false;
            }
        }
    }

    void UpdateRow(ColPtr col, ui64 row) override {
        std::string_view sv =
            static_cast<const ColumnString*>(col.get())->At(row);
        if (first_ || sv < min_) {
            min_ = sv;
            first_ = false;
        }
    }

    void ResizeGroups(ui64 group_count) override {
        group_mins_.resize(group_count);
        group_first_.resize(group_count, true);
    }

    void UpdateRowGrouped(const ColPtr& col, ui64 row, ui64 group_id) override {
        std::string_view sv =
            static_cast<const ColumnString*>(col.get())->At(row);
        if (group_first_[group_id] || sv < group_mins_[group_id]) {
            group_mins_[group_id] = sv;
            group_first_[group_id] = false;
        }
    }

    AggrPtr Clone() const override { return std::make_shared<AggrMinString>(); }

    ColPtr Result() override {
        std::vector<char> data(min_.begin(), min_.end());
        std::vector<ui64> offsets = {0, min_.size()};
        return std::make_shared<ColumnString>(std::move(data),
                                              std::move(offsets));
    }

    ColPtr GroupedResult(ui64 group_count) override {
        std::vector<char> data;
        std::vector<ui64> offsets(group_count + 1);
        offsets[0] = 0;
        for (ui64 i = 0; i < group_count; ++i) {
            data.insert(data.end(), group_mins_[i].begin(),
                        group_mins_[i].end());
            offsets[i + 1] = data.size();
        }
        group_mins_.clear();
        group_first_.clear();
        return std::make_shared<ColumnString>(std::move(data),
                                              std::move(offsets));
    }

private:
    std::string min_;
    bool first_ = true;
    std::vector<std::string> group_mins_;
    std::vector<bool> group_first_;
};

class AggrMaxString : public Aggr {
public:
    void Update(const ColPtr& col, const Column<ui8>& mask) override {
        const ColumnString* c = static_cast<const ColumnString*>(col.get());
        for (ui64 i = 0; i < mask.Size(); ++i) {
            if (!mask.At(i)) {
                continue;
            }
            std::string_view sv = c->At(i);
            if (first_ || sv > max_) {
                max_ = sv;
                first_ = false;
            }
        }
    }

    void UpdateRow(ColPtr col, ui64 row) override {
        std::string_view sv =
            static_cast<const ColumnString*>(col.get())->At(row);
        if (first_ || sv > max_) {
            max_ = sv;
            first_ = false;
        }
    }

    void ResizeGroups(ui64 group_count) override {
        group_maxs_.resize(group_count);
        group_first_.resize(group_count, true);
    }

    void UpdateRowGrouped(const ColPtr& col, ui64 row, ui64 group_id) override {
        std::string_view sv =
            static_cast<const ColumnString*>(col.get())->At(row);
        if (group_first_[group_id] || sv > group_maxs_[group_id]) {
            group_maxs_[group_id] = sv;
            group_first_[group_id] = false;
        }
    }

    AggrPtr Clone() const override { return std::make_shared<AggrMaxString>(); }

    ColPtr Result() override {
        std::vector<char> data(max_.begin(), max_.end());
        std::vector<ui64> offsets = {0, max_.size()};
        return std::make_shared<ColumnString>(std::move(data),
                                              std::move(offsets));
    }

    ColPtr GroupedResult(ui64 group_count) override {
        std::vector<char> data;
        std::vector<ui64> offsets(group_count + 1);
        offsets[0] = 0;
        for (ui64 i = 0; i < group_count; ++i) {
            data.insert(data.end(), group_maxs_[i].begin(),
                        group_maxs_[i].end());
            offsets[i + 1] = data.size();
        }
        group_maxs_.clear();
        group_first_.clear();
        return std::make_shared<ColumnString>(std::move(data),
                                              std::move(offsets));
    }

private:
    std::string max_;
    bool first_ = true;
    std::vector<std::string> group_maxs_;
    std::vector<bool> group_first_;
};
