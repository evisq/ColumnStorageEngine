#include <gtest/gtest.h>

#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "column/batch.h"
#include "column/col_ops.h"
#include "column/col_util.h"
#include "column/column_int_dt.h"
#include "column/column_string.h"
#include "expr/expr.h"
#include "test_util.h"

TEST(ColUtil, ConvertsTypesInBothDirections) {
  EXPECT_EQ(StrToColType("int8"), ColType::kInt8);
  EXPECT_EQ(StrToColType("int16"), ColType::kInt16);
  EXPECT_EQ(StrToColType("int32"), ColType::kInt32);
  EXPECT_EQ(StrToColType("int64"), ColType::kInt64);
  EXPECT_EQ(StrToColType("string"), ColType::kString);
  EXPECT_EQ(StrToColType("date"), ColType::kDate);
  EXPECT_EQ(StrToColType("datetime"), ColType::kDatetime);
  EXPECT_EQ(StrToColType("timestamp"), ColType::kDatetime);
  EXPECT_THROW(StrToColType("uuid"), std::runtime_error);
  EXPECT_EQ(ColTypeToStr(ColType::kInt32), "int32");
  EXPECT_EQ(ColTypeToStr(static_cast<ColType>(255)), "unknown");
}

TEST(ColUtil, DateAndDatetimeExposePartsAndOrdering) {
  IsqDate date{2024, 3, 9};
  EXPECT_EQ(date[0], 2024);
  EXPECT_EQ(date[1], 3);
  EXPECT_EQ(date[2], 9);
  EXPECT_THROW(date[3], std::runtime_error);
  EXPECT_LT((IsqDate{2024, 3, 9}), (IsqDate{2024, 3, 10}));

  IsqDatetime datetime{2024, 3, 9, 10, 11, 12};
  EXPECT_EQ(datetime[0], 2024);
  EXPECT_EQ(datetime[5], 12);
  EXPECT_THROW(datetime[6], std::runtime_error);
}

TEST(Column, StoresTypedValuesAndReadsRawBytes) {
  Column<i32> ints({1, -2, 3});
  EXPECT_EQ(ints.GetType(), ColType::kInt32);
  EXPECT_EQ(ints.Size(), 3);
  EXPECT_EQ(ints.At(1), -2);

  std::vector<i32> raw = {7, 8};
  ColPtr col = Column<i32>::FromBytes(
      reinterpret_cast<const char *>(raw.data()), raw.size());
  EXPECT_EQ(ColValues<i32>(col), raw);
}

TEST(ColumnString, StoresRowsAndChecksBounds) {
  EXPECT_EQ(ColumnString().Size(), 0);
  ColPtr col = MakeStrings({"alpha", "", "beta"});
  const auto *strings = static_cast<const ColumnString *>(col.get());
  EXPECT_EQ(strings->GetType(), ColType::kString);
  EXPECT_EQ(strings->Size(), 3);
  EXPECT_EQ(strings->At(0), "alpha");
  EXPECT_EQ(strings->At(1), "");
  EXPECT_THROW(strings->At(3), std::runtime_error);
  EXPECT_THROW((ColumnString(std::vector<char>{}, std::vector<ui64>{})),
               std::runtime_error);
  EXPECT_THROW((ColumnString(std::vector<char>{'a'}, {1, 1})),
               std::runtime_error);
  EXPECT_THROW((ColumnString(std::vector<char>{'a'}, {0, 1, 0})),
               std::runtime_error);
  EXPECT_THROW((ColumnString(std::vector<char>{'a'}, {0, 0})),
               std::runtime_error);
}

TEST(ColumnString, ReadsLegacyBytes) {
  std::vector<char> bytes = {'a', 'b'};
  std::vector<ui64> offsets = {0, 1, 2};
  const char *offset_bytes = reinterpret_cast<const char *>(offsets.data());
  bytes.insert(bytes.end(), offset_bytes,
               offset_bytes + offsets.size() * sizeof(ui64));
  EXPECT_EQ(
      StringValues(ColumnString::FromBytes(bytes.data(), bytes.size(), 2)),
      (std::vector<std::string>{"a", "b"}));
}

TEST(Batch, StoresColumnsAndCombinesMasks) {
  Batch batch({MakeCol<i32>({1, 2, 3})}, {1, 0, 1}, 3);
  EXPECT_EQ(batch.NumCols(), 1);
  EXPECT_EQ(batch.CntRows(), 3);
  EXPECT_EQ(batch.GetMask(), (std::vector<ui8>{1, 0, 1}));

  batch.FilterMask(std::make_shared<ConstVal<ui8>>(1));
  EXPECT_EQ(batch.GetMask(), (std::vector<ui8>{1, 1, 1}));
  batch.FilterMaskConj(std::make_shared<ConstVal<ui8>>(0));
  EXPECT_EQ(batch.GetMask(), (std::vector<ui8>{0, 0, 0}));
}

TEST(Batch, RejectsInconsistentShapes) {
  EXPECT_THROW((Batch({MakeCol<i32>({1})}, {1, 1}, 1)), std::runtime_error);
  EXPECT_THROW((Batch({MakeCol<i32>({1, 2})}, 1)), std::runtime_error);
  EXPECT_THROW((Batch({nullptr}, 1)), std::runtime_error);
  EXPECT_THROW(Batch({}, 0)[0], std::runtime_error);
}

TEST(ColOps, CreatesEmptySlicesAndConcatenatedColumns) {
  ColPtr ints = MakeCol<i32>({10, 20});
  ColPtr strings = MakeStrings({"a", "bc"});
  EXPECT_EQ(ColValues<i32>(ColOps::EmptyLike(ints)), std::vector<i32>{});
  EXPECT_EQ(StringValues(ColOps::EmptyLike(strings)),
            std::vector<std::string>{});
  EXPECT_EQ(ColValues<i32>(ColOps::SliceRow(ints, 1)), (std::vector<i32>{20}));
  EXPECT_EQ(StringValues(ColOps::SliceRow(strings, 1)),
            (std::vector<std::string>{"bc"}));

  std::vector<std::vector<ColPtr>> rows = {
      {ColOps::SliceRow(ints, 0), ColOps::SliceRow(strings, 0)},
      {ColOps::SliceRow(ints, 1), ColOps::SliceRow(strings, 1)},
  };
  EXPECT_EQ(ColValues<i32>(ColOps::ConcatCol(rows, 0, 0, 2)),
            (std::vector<i32>{10, 20}));
  EXPECT_EQ(StringValues(ColOps::ConcatCol(rows, 1, 0, 2)),
            (std::vector<std::string>{"a", "bc"}));
}

TEST(ColOps, ComparesNumbersDatesAndStrings) {
  ColPtr ints = MakeCol<i16>({1, 2});
  EXPECT_LT(ColOps::CompareCell(ints, 0, ints, 1), 0);
  EXPECT_EQ(ColOps::CompareCell(ints, 1, ints, 1), 0);

  ColPtr dates = MakeCol<IsqDate>({{2020, 1, 1}, {2021, 1, 1}});
  EXPECT_LT(ColOps::CompareCell(dates, 0, dates, 1), 0);

  ColPtr strings = MakeStrings({"abc", "abd"});
  EXPECT_GT(ColOps::CompareCell(strings, 1, strings, 0), 0);
}
