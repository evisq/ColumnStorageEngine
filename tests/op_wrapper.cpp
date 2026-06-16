#include <gtest/gtest.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "aggr/aggr_avg.h"
#include "aggr/aggr_count.h"
#include "aggr/aggr_count_distinct.h"
#include "aggr/aggr_minmax.h"
#include "aggr/aggr_sum.h"
#include "expr/bin_expr.h"
#include "expr/expr.h"
#include "op-wrapper/filter.h"
#include "op-wrapper/global_aggr.h"
#include "op-wrapper/group_by.h"
#include "op-wrapper/order_by.h"
#include "op-wrapper/order_by_limit.h"
#include "op-wrapper/scan.h"
#include "op-wrapper/select_col.h"
#include "reader/csv_reader.h"
#include "reader/isq_reader.h"
#include "test_util.h"

TEST(FilterOp, CombinesExistingMaskWithPredicate) {
  Batch batch({MakeCol<i32>({1, 2, 3})}, {1, 0, 1}, 3);
  ExprPtr predicate =
      std::make_shared<BinExpr>(std::make_shared<GetCol>(0),
                                std::make_shared<ConstVal<i32>>(2), kOp::kGe);
  FilterOp filter(
      std::make_shared<VectorOp>(std::vector<Batch>{std::move(batch)}),
      predicate);
  ASSERT_TRUE(filter.HasNext());
  EXPECT_EQ(filter.Next().GetMask(), (std::vector<ui8>{0, 0, 1}));
  EXPECT_FALSE(filter.HasNext());
}

TEST(SelectColOp, SelectsColumnsAndPreservesMask) {
  Batch batch({MakeCol<i32>({1, 2}), MakeStrings({"a", "b"})}, {0, 1}, 2);
  SelectColOp select(
      std::make_shared<VectorOp>(std::vector<Batch>{std::move(batch)}), {1});
  Batch result = select.Next();
  EXPECT_EQ(result.NumCols(), 1);
  EXPECT_EQ(result.GetMask(), (std::vector<ui8>{0, 1}));
  EXPECT_EQ(StringValues(result[0]), (std::vector<std::string>{"a", "b"}));
}

TEST(SelectColOp, HandlesBatchWithoutColumns) {
  SelectColOp select(
      std::make_shared<VectorOp>(std::vector<Batch>{Batch({}, {1, 0}, 2)}), {});
  Batch result = select.Next();
  EXPECT_EQ(result.NumCols(), 0);
  EXPECT_EQ(result.GetMask(), (std::vector<ui8>{1, 0}));
}

TEST(GlobalAggrOp, AggregatesMultipleBatches) {
  std::vector<Batch> batches;
  batches.emplace_back(std::vector<ColPtr>{MakeCol<i32>({1, 2})},
                       std::vector<ui8>{1, 0}, 2);
  batches.emplace_back(std::vector<ColPtr>{MakeCol<i32>({3})}, 1);
  GlobalAggrOp op(std::make_shared<VectorOp>(std::move(batches)),
                  {std::make_shared<AggrCount>()},
                  {std::make_shared<GetCol>(0)});
  EXPECT_TRUE(op.HasNext());
  Batch result = op.Next();
  EXPECT_EQ(ColValues<i64>(result[0]), (std::vector<i64>{2}));
  EXPECT_FALSE(op.HasNext());
}

TEST(GroupByOp, AggregatesGroupsWithoutAssumingOrder) {
  Batch batch({MakeStrings({"b", "a", "b"}), MakeCol<i32>({1, 1, 1})}, 3);
  GroupByOp op(std::make_shared<VectorOp>(std::vector<Batch>{std::move(batch)}),
               {std::make_shared<GetCol>(0)}, {std::make_shared<AggrCount>()},
               {std::make_shared<GetCol>(1)});
  Batch result = op.Next();
  ASSERT_EQ(result.CntRows(), 2);
  std::map<std::string, i64> groups;
  for (ui64 i = 0; i < result.CntRows(); ++i) {
    groups[std::string(
        static_cast<const ColumnString *>(result[0].get())->At(i))] =
        static_cast<const Column<i64> *>(result[1].get())->At(i);
  }
  EXPECT_EQ(groups, (std::map<std::string, i64>{{"a", 1}, {"b", 2}}));
}

TEST(GroupByOp, AggregatesMultipleGroupedStates) {
  Batch batch({MakeCol<i32>({1, 1, 2, 2, 2}),
               MakeStrings({"x", "x", "y", "y", "z"}),
               MakeCol<i32>({10, 20, 5, 7, 5})},
              5);
  GroupByOp op(std::make_shared<VectorOp>(std::vector<Batch>{std::move(batch)}),
               {std::make_shared<GetCol>(0)},
               {std::make_shared<AggrCount>(), std::make_shared<AggrSum<i32>>(),
                std::make_shared<AggrAvg<i32>>(),
                std::make_shared<AggrMin<i32>>(),
                std::make_shared<AggrMax<i32>>(),
                std::make_shared<AggrCountDistinctString>()},
               {std::make_shared<GetCol>(2), std::make_shared<GetCol>(2),
                std::make_shared<GetCol>(2), std::make_shared<GetCol>(2),
                std::make_shared<GetCol>(2), std::make_shared<GetCol>(1)});

  Batch result = op.Next();
  ASSERT_EQ(result.CntRows(), 2);
  std::map<i32, std::vector<i64>> groups;
  for (ui64 i = 0; i < result.CntRows(); ++i) {
    groups[static_cast<const Column<i32> *>(result[0].get())->At(i)] = {
        static_cast<const Column<i64> *>(result[1].get())->At(i),
        static_cast<const Column<i64> *>(result[2].get())->At(i),
        static_cast<const Column<i64> *>(result[3].get())->At(i),
        static_cast<const Column<i32> *>(result[4].get())->At(i),
        static_cast<const Column<i32> *>(result[5].get())->At(i),
        static_cast<const Column<i64> *>(result[6].get())->At(i)};
  }
  EXPECT_EQ(groups[1], (std::vector<i64>{2, 30, 15, 10, 20, 1}));
  EXPECT_EQ(groups[2], (std::vector<i64>{3, 17, 5, 5, 7, 2}));
}

TEST(GroupByOp, HandlesManyUniqueGroups) {
  constexpr ui64 kGroups = 10000;
  std::vector<i64> keys(kGroups);
  std::vector<i32> values(kGroups);
  for (ui64 i = 0; i < kGroups; ++i) {
    keys[i] = static_cast<i64>(i);
    values[i] = 1;
  }

  Batch batch({MakeCol<i64>(std::move(keys)), MakeCol<i32>(std::move(values))},
              kGroups);
  GroupByOp op(std::make_shared<VectorOp>(std::vector<Batch>{std::move(batch)}),
               {std::make_shared<GetCol>(0)}, {std::make_shared<AggrCount>()},
               {std::make_shared<GetCol>(1)});

  Batch result = op.Next();
  ASSERT_EQ(result.CntRows(), kGroups);
  EXPECT_EQ(ColValues<i64>(result[0]).front(), 0);
  EXPECT_EQ(ColValues<i64>(result[0]).back(), static_cast<i64>(kGroups - 1));
  for (i64 count : ColValues<i64>(result[1])) {
    EXPECT_EQ(count, 1);
  }
}

TEST(GroupByOp, AppliesEarlyGroupLimit) {
  Batch batch({MakeCol<i32>({1, 2, 3}), MakeCol<i32>({1, 1, 1})}, 3);
  GroupByOp op(std::make_shared<VectorOp>(std::vector<Batch>{std::move(batch)}),
               {std::make_shared<GetCol>(0)}, {std::make_shared<AggrCount>()},
               {std::make_shared<GetCol>(1)}, 2);
  EXPECT_EQ(op.Next().CntRows(), 2);
}

TEST(GroupByOp, ReturnsTypedEmptyColumns) {
  Batch batch({MakeCol<i32>({1}), MakeCol<i32>({1})}, {0}, 1);
  GroupByOp op(std::make_shared<VectorOp>(std::vector<Batch>{std::move(batch)}),
               {std::make_shared<GetCol>(0)}, {std::make_shared<AggrCount>()},
               {std::make_shared<GetCol>(1)});
  Batch result = op.Next();
  ASSERT_EQ(result.CntRows(), 0);
  EXPECT_EQ(result.NumCols(), 2);
  EXPECT_EQ(result[0]->GetType(), ColType::kInt32);
  EXPECT_EQ(result[1]->GetType(), ColType::kInt64);
}

TEST(OrderByOp, SortsMultipleBatchesAndRespectsMasks) {
  std::vector<Batch> batches;
  batches.emplace_back(
      std::vector<ColPtr>{MakeCol<i32>({3, 1}), MakeStrings({"c", "a"})},
      std::vector<ui8>{1, 1}, 2);
  batches.emplace_back(
      std::vector<ColPtr>{MakeCol<i32>({2, 0}), MakeStrings({"b", "skip"})},
      std::vector<ui8>{1, 0}, 2);
  OrderByOp op(std::make_shared<VectorOp>(std::move(batches)), {{0, true}});
  Batch result = op.Next();
  EXPECT_EQ(ColValues<i32>(result[0]), (std::vector<i32>{1, 2, 3}));
  EXPECT_EQ(StringValues(result[1]), (std::vector<std::string>{"a", "b", "c"}));
}

TEST(OrderByOp, HandlesEmptyResult) {
  Batch batch({MakeCol<i32>({1})}, {0}, 1);
  OrderByOp op(std::make_shared<VectorOp>(std::vector<Batch>{std::move(batch)}),
               {{0, true}});
  Batch result = op.Next();
  EXPECT_EQ(result.CntRows(), 0);
  ASSERT_EQ(result.NumCols(), 1);
  EXPECT_EQ(result[0]->GetType(), ColType::kInt32);
}

TEST(OrderByLimitOp, AppliesSortLimitAndOffset) {
  Batch batch({MakeCol<i32>({5, 1, 4, 2, 3})}, 5);
  OrderByLimitOp op(
      std::make_shared<VectorOp>(std::vector<Batch>{std::move(batch)}),
      {{0, true}}, 2, 1);
  Batch result = op.Next();
  EXPECT_EQ(ColValues<i32>(result[0]), (std::vector<i32>{2, 3}));
}

TEST(OrderByLimitOp, HandlesZeroLimit) {
  Batch batch({MakeCol<i32>({1, 2})}, 2);
  OrderByLimitOp op(
      std::make_shared<VectorOp>(std::vector<Batch>{std::move(batch)}),
      {{0, true}}, 0);
  EXPECT_EQ(op.Next().CntRows(), 0);
}

TEST(ScanOp, PullsBatchesFromReader) {
  TempFile scheme(".scheme.csv");
  TempFile csv(".csv");
  TempFile isq(".isq");
  scheme.Write("id,int32,\n");
  csv.Write("1\n2\n");
  ConvertCsvToIsq(csv.String(), scheme.String(), isq.String());

  ScanOp scan{IsqReader(isq.String())};
  ASSERT_TRUE(scan.HasNext());
  EXPECT_EQ(ColValues<i32>(scan.Next()[0]), (std::vector<i32>{1, 2}));
  EXPECT_FALSE(scan.HasNext());
}
