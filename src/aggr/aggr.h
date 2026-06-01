#pragma once

#include <memory>

#include "column/column.h"
#include "column/column_int_dt.h"

class Aggr;
using AggrPtr = std::shared_ptr<Aggr>;

class Aggr {
public:
    virtual void UpdateRow(ColPtr col, ui64 row) = 0;
    virtual AggrPtr Clone() const = 0;
    virtual ~Aggr() = default;
    virtual void Update(const ColPtr& col, const Column<ui8>& mask) = 0;
    virtual ColPtr Result() = 0;
};
