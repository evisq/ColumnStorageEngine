#pragma once

#include <boost/unordered/unordered_flat_map.hpp>
#include <climits>
#include <string>
#include <string_view>
#include <vector>

#include "aggr/aggr.h"
#include "column/col_ops.h"
#include "column/column_int_dt.h"
#include "column/column_string.h"
#include "expr/expr.h"
#include "op-wrapper/op.h"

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

            std::vector<ColPtr> key_cols, agg_cols;
            for (ExprPtr& e : key_exprs_) key_cols.push_back(e->Eval(batch));
            for (ExprPtr& e : agg_exprs_) agg_cols.push_back(e->Eval(batch));
            if (key_col_protos_.empty()) {
                key_col_protos_ = key_cols;
            }

            std::string key;
            for (ui64 row = 0; row < batch.CntRows(); ++row) {
                if (!mask[row]) continue;
                key.clear();
                for (const ColPtr& kc : key_cols) {
                    AppendKeyCell(key, kc, row);
                }
                auto it = groups_.find(key);
                if (it == groups_.end()) {
                    if (limit_ != ULLONG_MAX && groups_.size() >= limit_)
                        continue;
                    auto [new_it, _] = groups_.emplace(key, Group{});
                    it = new_it;
                    it->second.keys.reserve(key_cols.size());
                    for (const ColPtr& kc : key_cols)
                        it->second.keys.push_back(ColOps::SliceRow(kc, row));
                    for (AggrPtr& p : aggr_protos_)
                        it->second.aggrs.push_back(p->Clone());
                }
                for (ui64 i = 0; i < agg_cols.size(); ++i) {
                    it->second.aggrs[i]->UpdateRow(agg_cols[i], row);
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

    struct Group {
        std::vector<ColPtr> keys;
        std::vector<AggrPtr> aggrs;
    };

    Batch BuildResult() {
        const ui64 count = groups_.size();
        std::vector<std::vector<ColPtr>> keys;
        std::vector<std::vector<ColPtr>> aggrs;
        keys.reserve(count);
        aggrs.reserve(count);
        for (const auto& [_, group] : groups_) {
            keys.push_back(group.keys);
            std::vector<ColPtr> row;
            row.reserve(group.aggrs.size());
            for (const AggrPtr& aggr : group.aggrs)
                row.push_back(aggr->Result());
            aggrs.push_back(std::move(row));
        }
        std::vector<ColPtr> result_cols;
        result_cols.reserve(key_exprs_.size() + aggr_protos_.size());
        for (ui64 i = 0; i < key_exprs_.size(); ++i) {
            if (count == 0) {
                if (i < key_col_protos_.size()) {
                    result_cols.push_back(
                        ColOps::EmptyLike(key_col_protos_[i]));
                }
            } else {
                result_cols.push_back(ColOps::ConcatCol(keys, i, 0, count));
            }
        }
        for (ui64 i = 0; i < aggr_protos_.size(); ++i) {
            if (count == 0) {
                result_cols.push_back(
                    ColOps::EmptyLike(aggr_protos_[i]->Result()));
            } else {
                result_cols.push_back(ColOps::ConcatCol(aggrs, i, 0, count));
            }
        }
        return Batch(std::move(result_cols), count);
    }

    OpPtr op_;
    std::vector<ExprPtr> key_exprs_;
    std::vector<AggrPtr> aggr_protos_;
    std::vector<ExprPtr> agg_exprs_;
    ui64 limit_;
    boost::unordered_flat_map<std::string, Group> groups_;
    std::vector<ColPtr> key_col_protos_;
    bool done_ = false;
};
