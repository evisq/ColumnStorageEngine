#pragma once

#include <limits>
#include <type_traits>

#include "column/column_string.h"
#include "expr/expr.h"

struct ArithmOp {
    template <typename T>
    static ColPtr Exec(const Column<T>& left, const ColPtr& right, kOp op) {
        if constexpr (!std::is_arithmetic_v<T>) {
            SEND_MESSAGE("Date/Datetime arithmetic operation is not supported");
        } else {
            ASSERT_WITH_MESSAGE(right->GetType() == left.GetType(),
                                "Arithmetic column types do not match");
            ASSERT_WITH_MESSAGE(right->Size() == left.Size(),
                                "Arithmetic column sizes do not match");
            const Column<T>* r = static_cast<const Column<T>*>(right.get());
            std::vector<i64> result(left.Size());
            for (ui64 i = 0; i < left.Size(); ++i) {
                i64 li = static_cast<i64>(left.At(i));
                i64 ri = static_cast<i64>(r->At(i));
                switch (op) {
                    case kOp::kAdd:
                        ASSERT_WITH_MESSAGE(
                            !__builtin_add_overflow(li, ri, &result[i]),
                            "Integer addition overflow");
                        break;
                    case kOp::kSub:
                        ASSERT_WITH_MESSAGE(
                            !__builtin_sub_overflow(li, ri, &result[i]),
                            "Integer subtraction overflow");
                        break;
                    case kOp::kMul:
                        ASSERT_WITH_MESSAGE(
                            !__builtin_mul_overflow(li, ri, &result[i]),
                            "Integer multiplication overflow");
                        break;
                    case kOp::kDiv:
                        ASSERT_WITH_MESSAGE(ri != 0, "Division by zero");
                        ASSERT_WITH_MESSAGE(
                            li != std::numeric_limits<i64>::min() || ri != -1,
                            "Integer division overflow");
                        result[i] = li / ri;
                        break;
                    default:
                        SEND_MESSAGE("It's not an arithmetic operation");
                }
            }
            return std::make_shared<Column<i64>>(std::move(result));
        }
    }

    static ColPtr Exec(const ColumnString&, const ColPtr&, kOp) {
        SEND_MESSAGE("String arithmetic operation is not supported");
    }
};
