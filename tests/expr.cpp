#include <gtest/gtest.h>

#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include "expr/arithm_op.h"
#include "expr/bin_expr.h"
#include "expr/case_when.h"
#include "expr/date_form.h"
#include "expr/expr.h"
#include "expr/like_expr.h"
#include "expr/regexp_replace.h"
#include "test_util.h"

TEST(Expr, GetsColumnsAndCreatesConstants) {
  Batch batch({MakeCol<i32>({1, 2}), MakeStrings({"a", "b"})}, 2);
  EXPECT_EQ(ColValues<i32>(GetCol(0).Eval(batch)), (std::vector<i32>{1, 2}));
  EXPECT_EQ(ColValues<i32>(ConstVal<i32>(7).Eval(batch)),
            (std::vector<i32>{7, 7}));
  EXPECT_EQ(StringValues(ConstValString(std::string("x")).Eval(batch)),
            (std::vector<std::string>{"x", "x"}));
}

TEST(Expr, ExtractsDateAndDatetimeParts) {
  Batch dates({MakeCol<IsqDate>({{2024, 3, 9}})}, 1);
  EXPECT_EQ(
      ColValues<i16>(ExtractExpr(std::make_shared<GetCol>(0), 0).Eval(dates)),
      (std::vector<i16>{2024}));

  Batch datetimes({MakeCol<IsqDatetime>({{2024, 3, 9, 10, 11, 12}})}, 1);
  EXPECT_EQ(ColValues<i16>(
                ExtractExpr(std::make_shared<GetCol>(0), 4).Eval(datetimes)),
            (std::vector<i16>{11}));
}

TEST(Expr, CalculatesStringLengths) {
  Batch batch({MakeStrings({"", "abc"})}, 2);
  EXPECT_EQ(ColValues<i64>(LengthExpr(std::make_shared<GetCol>(0)).Eval(batch)),
            (std::vector<i64>{0, 3}));
}

TEST(BinExpr, ComparesNumericAndStringColumns) {
  Batch ints({MakeCol<i32>({1, 2, 3}), MakeCol<i32>({2, 2, 1})}, 3);
  auto left = std::make_shared<GetCol>(0);
  auto right = std::make_shared<GetCol>(1);
  EXPECT_EQ(ColValues<ui8>(BinExpr(left, right, kOp::kLs).Eval(ints)),
            (std::vector<ui8>{1, 0, 0}));
  EXPECT_EQ(ColValues<ui8>(BinExpr(left, right, kOp::kLe).Eval(ints)),
            (std::vector<ui8>{1, 1, 0}));
  EXPECT_EQ(ColValues<ui8>(BinExpr(left, right, kOp::kGs).Eval(ints)),
            (std::vector<ui8>{0, 0, 1}));
  EXPECT_EQ(ColValues<ui8>(BinExpr(left, right, kOp::kGe).Eval(ints)),
            (std::vector<ui8>{0, 1, 1}));
  EXPECT_EQ(ColValues<ui8>(BinExpr(left, right, kOp::kEq).Eval(ints)),
            (std::vector<ui8>{0, 1, 0}));
  EXPECT_EQ(ColValues<ui8>(BinExpr(left, right, kOp::kNe).Eval(ints)),
            (std::vector<ui8>{1, 0, 1}));

  Batch strings({MakeStrings({"a", "b"}), MakeStrings({"a", "a"})}, 2);
  EXPECT_EQ(ColValues<ui8>(BinExpr(left, right, kOp::kGs).Eval(strings)),
            (std::vector<ui8>{0, 1}));
}

TEST(BinExpr, CalculatesArithmeticAndLogic) {
  Batch ints({MakeCol<i32>({8, 9}), MakeCol<i32>({2, 3})}, 2);
  auto left = std::make_shared<GetCol>(0);
  auto right = std::make_shared<GetCol>(1);
  EXPECT_EQ(ColValues<i64>(BinExpr(left, right, kOp::kAdd).Eval(ints)),
            (std::vector<i64>{10, 12}));
  EXPECT_EQ(ColValues<i64>(BinExpr(left, right, kOp::kSub).Eval(ints)),
            (std::vector<i64>{6, 6}));
  EXPECT_EQ(ColValues<i64>(BinExpr(left, right, kOp::kMul).Eval(ints)),
            (std::vector<i64>{16, 27}));
  EXPECT_EQ(ColValues<i64>(BinExpr(left, right, kOp::kDiv).Eval(ints)),
            (std::vector<i64>{4, 3}));

  Batch logic({}, 2);
  auto yes = std::make_shared<ConstVal<ui8>>(1);
  auto no = std::make_shared<ConstVal<ui8>>(0);
  EXPECT_EQ(ColValues<ui8>(BinExpr(yes, no, kOp::kAnd).Eval(logic)),
            (std::vector<ui8>{0, 0}));
  EXPECT_EQ(ColValues<ui8>(BinExpr(yes, no, kOp::kOr).Eval(logic)),
            (std::vector<ui8>{1, 1}));
}

TEST(ArithmOp, RejectsUnsupportedColumnsAndOperations) {
  ColPtr strings = MakeStrings({"a"});
  EXPECT_THROW(ArithmOp::Exec(*static_cast<ColumnString *>(strings.get()),
                              strings, kOp::kAdd),
               std::runtime_error);
  Column<i32> ints({1});
  EXPECT_THROW(ArithmOp::Exec(ints, MakeCol<i32>({1}), kOp::kEq),
               std::runtime_error);
  EXPECT_THROW(ArithmOp::Exec(ints, MakeCol<i64>({1}), kOp::kAdd),
               std::runtime_error);
  EXPECT_THROW(ArithmOp::Exec(ints, MakeCol<i32>({1, 2}), kOp::kAdd),
               std::runtime_error);
  EXPECT_THROW(ArithmOp::Exec(ints, MakeCol<i32>({0}), kOp::kDiv),
               std::runtime_error);
  Column<i64> min({std::numeric_limits<i64>::min()});
  EXPECT_THROW(ArithmOp::Exec(min, MakeCol<i64>({-1}), kOp::kDiv),
               std::runtime_error);
  Column<i64> max({std::numeric_limits<i64>::max()});
  EXPECT_THROW(ArithmOp::Exec(max, MakeCol<i64>({1}), kOp::kAdd),
               std::runtime_error);
}

TEST(CmpOp, RejectsMismatchedColumnsAndOperations) {
  Column<i32> ints({1});
  EXPECT_THROW(CmpOp::Exec(ints, MakeCol<i64>({1}), kOp::kEq),
               std::runtime_error);
  EXPECT_THROW(CmpOp::Exec(ints, MakeCol<i32>({1, 2}), kOp::kEq),
               std::runtime_error);
  EXPECT_THROW(CmpOp::Exec(ints, MakeCol<i32>({1}), kOp::kAdd),
               std::runtime_error);
}

TEST(LikeExpr, SupportsPercentUnderscoreAndNegation) {
  Batch batch({MakeStrings({"google", "goggle", "other", ""})}, 4);
  auto col = std::make_shared<GetCol>(0);
  EXPECT_EQ(ColValues<ui8>(LikeExpr(col, std::string("g%le")).Eval(batch)),
            (std::vector<ui8>{1, 1, 0, 0}));
  EXPECT_EQ(ColValues<ui8>(LikeExpr(col, std::string("g_ogle")).Eval(batch)),
            (std::vector<ui8>{1, 0, 0, 0}));
  EXPECT_EQ(
      ColValues<ui8>(LikeExpr(col, std::string("%google%"), true).Eval(batch)),
      (std::vector<ui8>{0, 1, 1, 1}));
}

TEST(DateFormExpr, FormatsAndRepeatsDatetimeParts) {
  Batch batch({MakeCol<IsqDatetime>({{2024, 3, 9, 4, 5, 6}})}, 1);
  DateFormExpr expr(std::make_shared<GetCol>(0),
                    std::string("%Y-%m-%d %H:%M:%S %Y"));
  EXPECT_EQ(StringValues(expr.Eval(batch)),
            (std::vector<std::string>{"2024-03-09 04:05:06 2024"}));
}

TEST(RegexpReplaceExpr, ReplacesCaptureGroups) {
  Batch batch({MakeStrings({"https://www.example.com/path", "plain"})}, 2);
  RegexpReplaceExpr expr(std::make_shared<GetCol>(0),
                         std::string("^https?://(?:www\\.)?([^/]+)/.*$"),
                         std::string("\\1"));
  EXPECT_EQ(StringValues(expr.Eval(batch)),
            (std::vector<std::string>{"example.com", "plain"}));
}

TEST(CaseWhenExpr, UsesFirstMatchingCaseAndDefaults) {
  Batch batch({MakeCol<i32>({1, 2, 3})}, 3);
  auto col = std::make_shared<GetCol>(0);
  std::vector<std::pair<ExprPtr, ExprPtr>> cases = {
      {std::make_shared<BinExpr>(col, std::make_shared<ConstVal<i32>>(2),
                                 kOp::kGe),
       std::make_shared<ConstVal<i32>>(10)},
      {std::make_shared<BinExpr>(col, std::make_shared<ConstVal<i32>>(3),
                                 kOp::kEq),
       std::make_shared<ConstVal<i32>>(20)},
  };
  EXPECT_EQ(ColValues<i32>(CaseWhenExpr(std::move(cases)).Eval(batch)),
            (std::vector<i32>{0, 10, 10}));
}

TEST(CaseWhenExpr, SupportsStringsAndRejectsEmptyCases) {
  Batch batch({}, 2);
  std::vector<std::pair<ExprPtr, ExprPtr>> cases = {
      {std::make_shared<ConstVal<ui8>>(1),
       std::make_shared<ConstValString>(std::string("x"))},
  };
  EXPECT_EQ(StringValues(CaseWhenExpr(std::move(cases)).Eval(batch)),
            (std::vector<std::string>{"x", "x"}));

  std::vector<std::pair<ExprPtr, ExprPtr>> empty;
  EXPECT_THROW(CaseWhenExpr(std::move(empty)), std::runtime_error);
}

TEST(Expr, RejectsInvalidInputTypes) {
  Batch ints({MakeCol<i32>({1})}, 1);
  Batch strings({MakeStrings({"x"})}, 1);
  EXPECT_THROW(GetCol(1).Eval(ints), std::runtime_error);
  EXPECT_THROW(ExtractExpr(std::make_shared<GetCol>(0), 0).Eval(ints),
               std::runtime_error);
  EXPECT_THROW(LengthExpr(std::make_shared<GetCol>(0)).Eval(ints),
               std::runtime_error);
  EXPECT_THROW(
      LikeExpr(std::make_shared<GetCol>(0), std::string("%")).Eval(ints),
      std::runtime_error);
  EXPECT_THROW(DateFormExpr(std::make_shared<GetCol>(0), std::string("%Y"))
                   .Eval(strings),
               std::runtime_error);
  EXPECT_THROW(RegexpReplaceExpr(std::make_shared<GetCol>(0), std::string("x"),
                                 std::string("y"))
                   .Eval(ints),
               std::runtime_error);

  std::vector<std::pair<ExprPtr, ExprPtr>> cases = {
      {std::make_shared<ConstVal<ui8>>(1), std::make_shared<ConstVal<i32>>(1)},
      {std::make_shared<ConstVal<ui8>>(0), std::make_shared<ConstVal<i64>>(2)},
  };
  EXPECT_THROW(CaseWhenExpr(std::move(cases)).Eval(ints), std::runtime_error);
}
