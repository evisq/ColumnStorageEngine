#pragma once

#include <memory>

#include "column/column.h"
#include "column/column_int_dt.h"

class Aggr;
using AggrPtr = std::shared_ptr<Aggr>;

class Aggr {
public:
    virtual void UpdateRow(ColPtr col, ui64 row) = 0;
    virtual void ResizeGroups(ui64 group_count) = 0;
    virtual void UpdateRowGrouped(const ColPtr& col, ui64 row,
                                  ui64 group_id) = 0;
    virtual AggrPtr Clone() const = 0;
    virtual ~Aggr() = default;
    virtual void Update(const ColPtr& col, const Column<ui8>& mask) = 0;
    virtual ColPtr Result() = 0;
    virtual ColPtr GroupedResult(ui64 group_count) = 0;
};
