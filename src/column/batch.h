#pragma once

#include <memory>

#include "column/column.h"
#include "util/alias.h"
#include "util/assert.h"

class Expr;
using ExprPtr = std::shared_ptr<Expr>;

class Batch {
public:
    Batch(std::vector<ColPtr> cols, ui64 cnt_rows)
        : cols_(std::move(cols)), mask_(cnt_rows, 1), cnt_rows_(cnt_rows) {
        Validate();
    }
    Batch(std::vector<ColPtr> cols, std::vector<ui8> mask, ui64 cnt_rows)
        : cols_(std::move(cols)), mask_(std::move(mask)), cnt_rows_(cnt_rows) {
        Validate();
    }
    ~Batch() = default;

    ui64 NumCols() const { return cols_.size(); }
    ui64 CntRows() const { return cnt_rows_; }
    const std::vector<ui8>& GetMask() const { return mask_; }

    void FilterMask(ExprPtr filter);
    void FilterMaskConj(ExprPtr filter);

    const ColPtr& operator[](ui64 j) const {
        ASSERT_WITH_MESSAGE(j < cols_.size(),
                            "Column index is outside the batch");
        return cols_[j];
    }

private:
    void Validate() const {
        ASSERT_WITH_MESSAGE(mask_.size() == cnt_rows_,
                            "Mask size does not match row count");
        for (const ColPtr& col : cols_) {
            ASSERT_WITH_MESSAGE(col != nullptr, "Column must not be null");
            ASSERT_WITH_MESSAGE(col->Size() == cnt_rows_,
                                "Column size does not match row count");
        }
    }

    std::vector<ColPtr> cols_;
    std::vector<ui8> mask_;
    ui64 cnt_rows_ = 0;
};
