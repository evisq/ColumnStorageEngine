#pragma once

#include <boost/unordered/unordered_flat_map.hpp>
#include <climits>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "aggr/aggr.h"
#include "column/column_int_dt.h"
#include "column/column_string.h"
#include "expr/expr.h"
#include "op-wrapper/op.h"
#include "util/assert.h"

class GroupByOp : public Op {
public:
    GroupByOp(OpPtr op, std::vector<ExprPtr>&& key_exprs,
              std::vector<AggrPtr>&& aggr_protos,
              std::vector<ExprPtr>&& agg_exprs, ui64 limit = ULLONG_MAX)
        : op_(std::move(op)),
          key_exprs_(std::move(key_exprs)),
          aggr_protos_(std::move(aggr_protos)),
          agg_exprs_(std::move(agg_exprs)),
          limit_(limit) {}

    bool HasNext() override { return !done_; }

    Batch Next() override {
        while (op_->HasNext()) {
            Batch batch = op_->Next();
            const std::vector<ui8>& mask = batch.GetMask();

            std::vector<ColPtr> key_cols(key_exprs_.size());
            std::vector<ColPtr> agg_cols(agg_exprs_.size());
            for (ui64 i = 0; i < key_exprs_.size(); ++i) {
                key_cols[i] = key_exprs_[i]->Eval(batch);
            }
            for (ui64 i = 0; i < agg_exprs_.size(); ++i) {
                agg_cols[i] = agg_exprs_[i]->Eval(batch);
            }
            if (!key_columns_initialized_) {
                InitializeKeyResultColumns(key_cols);
            }

            std::string key;
            for (ui64 row = 0; row < batch.CntRows(); ++row) {
                if (!mask[row]) continue;
                key.clear();
                for (const ColPtr& kc : key_cols) {
                    AppendKeyCell(key, kc, row);
                }
                auto it = group_ids_.find(key);
                ui64 group_id = 0;
                if (it == group_ids_.end()) {
                    if (limit_ != ULLONG_MAX && group_count_ >= limit_)
                        continue;
                    group_id = group_count_;
                    auto [new_it, _] = group_ids_.emplace(key, group_id);
                    it = new_it;
                    ++group_count_;
                    AppendKeyResultRow(key_cols, row);
                    for (AggrPtr& p : aggr_protos_) {
                        p->ResizeGroups(group_count_);
                    }
                } else {
                    group_id = it->second;
                }
                for (ui64 i = 0; i < agg_cols.size(); ++i) {
                    aggr_protos_[i]->UpdateRowGrouped(agg_cols[i], row,
                                                      group_id);
                }
            }
        }
        done_ = true;
        return BuildResult();
    }

private:
    static void AppendKeyCell(std::string& key, const ColPtr& col, ui64 row) {
        switch (col->GetType()) {
            case ColType::kInt8: {
                i8 v = static_cast<const Column<i8>*>(col.get())->At(row);
                key.append(reinterpret_cast<const char*>(&v), sizeof(v));
                break;
            }
            case ColType::kInt16: {
                i16 v = static_cast<const Column<i16>*>(col.get())->At(row);
                key.append(reinterpret_cast<const char*>(&v), sizeof(v));
                break;
            }
            case ColType::kInt32: {
                i32 v = static_cast<const Column<i32>*>(col.get())->At(row);
                key.append(reinterpret_cast<const char*>(&v), sizeof(v));
                break;
            }
            case ColType::kInt64: {
                i64 v = static_cast<const Column<i64>*>(col.get())->At(row);
                key.append(reinterpret_cast<const char*>(&v), sizeof(v));
                break;
            }
            case ColType::kDate: {
                IsqDate v =
                    static_cast<const Column<IsqDate>*>(col.get())->At(row);
                key.append(reinterpret_cast<const char*>(&v), sizeof(v));
                break;
            }
            case ColType::kDatetime: {
                IsqDatetime v =
                    static_cast<const Column<IsqDatetime>*>(col.get())->At(row);
                key.append(reinterpret_cast<const char*>(&v), sizeof(v));
                break;
            }
            case ColType::kString: {
                std::string_view sv =
                    static_cast<const ColumnString*>(col.get())->At(row);
                ui32 len = static_cast<ui32>(sv.size());
                key.append(reinterpret_cast<const char*>(&len), 4);
                key.append(sv.data(), len);
                break;
            }
        }
    }

    class KeyColumnBuilder {
    public:
        virtual ~KeyColumnBuilder() = default;
        virtual void AppendFrom(const ColPtr& col, ui64 row) = 0;
        virtual ColPtr Build() = 0;
    };

    template <typename T>
    class TypedKeyColumnBuilder : public KeyColumnBuilder {
    public:
        void AppendFrom(const ColPtr& col, ui64 row) override {
            values_.push_back(
                static_cast<const Column<T>*>(col.get())->At(row));
        }

        ColPtr Build() override {
            return std::make_shared<Column<T>>(std::move(values_));
        }

    private:
        std::vector<T> values_;
    };

    class StringKeyColumnBuilder : public KeyColumnBuilder {
    public:
        StringKeyColumnBuilder() : offsets_{0} {}

        void AppendFrom(const ColPtr& col, ui64 row) override {
            std::string_view sv =
                static_cast<const ColumnString*>(col.get())->At(row);
            data_.insert(data_.end(), sv.begin(), sv.end());
            offsets_.push_back(data_.size());
        }

        ColPtr Build() override {
            return std::make_shared<ColumnString>(std::move(data_),
                                                  std::move(offsets_));
        }

    private:
        std::vector<char> data_;
        std::vector<ui64> offsets_;
    };

    static std::unique_ptr<KeyColumnBuilder> MakeKeyColumnBuilder(
        ColType type) {
        switch (type) {
            case ColType::kInt8:
                return std::make_unique<TypedKeyColumnBuilder<i8>>();
            case ColType::kInt16:
                return std::make_unique<TypedKeyColumnBuilder<i16>>();
            case ColType::kInt32:
                return std::make_unique<TypedKeyColumnBuilder<i32>>();
            case ColType::kInt64:
                return std::make_unique<TypedKeyColumnBuilder<i64>>();
            case ColType::kDate:
                return std::make_unique<TypedKeyColumnBuilder<IsqDate>>();
            case ColType::kDatetime:
                return std::make_unique<TypedKeyColumnBuilder<IsqDatetime>>();
            case ColType::kString:
                return std::make_unique<StringKeyColumnBuilder>();
        }
        return nullptr;
    }

    void InitializeKeyResultColumns(const std::vector<ColPtr>& key_cols) {
        key_result_cols_.resize(key_cols.size());
        for (ui64 i = 0; i < key_cols.size(); ++i) {
            key_result_cols_[i] = MakeKeyColumnBuilder(key_cols[i]->GetType());
        }
        key_columns_initialized_ = true;
    }

    void AppendKeyResultRow(const std::vector<ColPtr>& key_cols, ui64 row) {
        ASSERT_WITH_MESSAGE(key_cols.size() == key_result_cols_.size(),
                            "Group key column count changed");
        for (ui64 i = 0; i < key_cols.size(); ++i) {
            key_result_cols_[i]->AppendFrom(key_cols[i], row);
        }
    }

    Batch BuildResult() {
        std::vector<ColPtr> result_cols(key_result_cols_.size() +
                                        aggr_protos_.size());
        for (ui64 i = 0; i < key_result_cols_.size(); ++i) {
            result_cols[i] = key_result_cols_[i]->Build();
        }
        for (ui64 i = 0; i < aggr_protos_.size(); ++i) {
            result_cols[key_result_cols_.size() + i] =
                aggr_protos_[i]->GroupedResult(group_count_);
        }
        Batch result(std::move(result_cols), group_count_);
        group_ids_.clear();
        key_result_cols_.clear();
        return result;
    }

    OpPtr op_;
    std::vector<ExprPtr> key_exprs_;
    std::vector<AggrPtr> aggr_protos_;
    std::vector<ExprPtr> agg_exprs_;
    ui64 limit_;
    boost::unordered_flat_map<std::string, ui64> group_ids_;
    std::vector<std::unique_ptr<KeyColumnBuilder>> key_result_cols_;
    ui64 group_count_ = 0;
    bool key_columns_initialized_ = false;
    bool done_ = false;
};
