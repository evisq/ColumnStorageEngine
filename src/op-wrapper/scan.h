#pragma once
#include <utility>
#include <vector>

#include "op-wrapper/op.h"
#include "reader/isq_reader.h"

class ScanOp : public Op {
public:
    explicit ScanOp(IsqReader&& reader) : reader_(std::move(reader)) {}

    bool HasNext() override { return reader_.HasNext(); }

    Batch Next() override { return reader_.Next(); }

private:
    IsqReader reader_;
};
