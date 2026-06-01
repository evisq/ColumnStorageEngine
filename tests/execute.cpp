#include <gtest/gtest.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "aggr/aggr_count.h"
#include "execute/query_builder.h"
#include "execute/query_registry.h"
#include "reader/csv_reader.h"
#include "reader/isq_reader.h"
#include "test_util.h"

using namespace query;

TEST(QueryBuilder, BuildsExpressionDsl) {
  Batch batch({MakeCol<i32>({1, 2}), MakeStrings({"abc", "x"})}, 2);
  EXPECT_EQ(ColValues<ui8>(Eq(Col(0), Val<i32>(2))->Eval(batch)),
            (std::vector<ui8>{0, 1}));
  EXPECT_EQ(ColValues<i64>(Add(Col(0), Val<i32>(3))->Eval(batch)),
            (std::vector<i64>{4, 5}));
  EXPECT_EQ(ColValues<ui8>(Like(Col(1), "%b%")->Eval(batch)),
            (std::vector<ui8>{1, 0}));
  EXPECT_EQ(StringValues(Str("q")->Eval(batch)),
            (std::vector<std::string>{"q", "q"}));
}

TEST(QueryBuilder, BuildsEveryExpressionAndAggregationHelper) {
  Batch batch(
      {MakeCol<i32>({1, 2}), MakeStrings({"abc", "x"}),
       MakeCol<IsqDatetime>({{2024, 1, 2, 3, 4, 5}, {2025, 6, 7, 8, 9, 10}})},
      2);
  EXPECT_EQ(ColValues<ui8>(Ne(Col(0), Val<i32>(2))->Eval(batch)),
            (std::vector<ui8>{1, 0}));
  EXPECT_EQ(ColValues<ui8>(Ge(Col(0), Val<i32>(2))->Eval(batch)),
            (std::vector<ui8>{0, 1}));
  EXPECT_EQ(ColValues<ui8>(Le(Col(0), Val<i32>(1))->Eval(batch)),
            (std::vector<ui8>{1, 0}));
  EXPECT_EQ(ColValues<i64>(Sub(Col(0), Val<i32>(1))->Eval(batch)),
            (std::vector<i64>{0, 1}));
  EXPECT_EQ(
      ColValues<ui8>(
          And(Eq(Col(0), Val<i32>(1)), Eq(Col(0), Val<i32>(2)))->Eval(batch)),
      (std::vector<ui8>{0, 0}));
  EXPECT_EQ(
      ColValues<ui8>(
          Or(Eq(Col(0), Val<i32>(1)), Eq(Col(0), Val<i32>(2)))->Eval(batch)),
      (std::vector<ui8>{1, 1}));
  EXPECT_EQ(ColValues<ui8>(NotLike(Col(1), "%b%")->Eval(batch)),
            (std::vector<ui8>{0, 1}));
  EXPECT_EQ(ColValues<i16>(Extract(Col(2), 0)->Eval(batch)),
            (std::vector<i16>{2024, 2025}));
  EXPECT_EQ(ColValues<i64>(Length(Col(1))->Eval(batch)),
            (std::vector<i64>{3, 1}));
  EXPECT_EQ(StringValues(DateForm(Col(2), "%Y")->Eval(batch)),
            (std::vector<std::string>{"2024", "2025"}));
  EXPECT_EQ(StringValues(RegexpReplace(Col(1), "a", "A")->Eval(batch)),
            (std::vector<std::string>{"Abc", "x"}));
  EXPECT_EQ(StringValues(
                CaseWhen({{Eq(Col(0), Val<i32>(1)), Str("yes")}})->Eval(batch)),
            (std::vector<std::string>{"yes", ""}));

  EXPECT_NE(std::dynamic_pointer_cast<AggrCount>(Count()), nullptr);
  EXPECT_NE(
      std::dynamic_pointer_cast<AggrCountDistinctString>(CountDistinctString()),
      nullptr);
  EXPECT_NE(std::dynamic_pointer_cast<AggrMinString>(MinString()), nullptr);
  EXPECT_NE(std::dynamic_pointer_cast<AggrSum<i32>>(Sum<i32>()), nullptr);
  EXPECT_NE(std::dynamic_pointer_cast<AggrAvg<i32>>(Avg<i32>()), nullptr);
  EXPECT_NE(
      std::dynamic_pointer_cast<AggrCountDistinct<i32>>(CountDistinct<i32>()),
      nullptr);
  EXPECT_NE(std::dynamic_pointer_cast<AggrMin<i32>>(Min<i32>()), nullptr);
  EXPECT_NE(std::dynamic_pointer_cast<AggrMax<i32>>(Max<i32>()), nullptr);
}

TEST(QueryBuilder, BuildsRowsPlanWithProjectionAndOrdering) {
  TempFile scheme(".scheme.csv");
  TempFile csv(".csv");
  TempFile isq(".isq");
  scheme.Write("id,int32,\nname,string,\n");
  csv.Write("3,c\n1,a\n2,b\n");
  ConvertCsvToIsq(csv.String(), scheme.String(), isq.String());

  IsqReader reader(isq.String());
  QuerySpec spec;
  spec.scan_cols = {0, 1};
  spec.filter = Gt(Col(0), Val<i32>(1));
  spec.order_by = {{0, true}};
  spec.projection = {1};
  OpPtr plan = BuildPlan(std::move(reader), std::move(spec));
  ASSERT_TRUE(plan->HasNext());
  Batch result = plan->Next();
  EXPECT_EQ(StringValues(result[0]), (std::vector<std::string>{"b", "c"}));
}

TEST(QueryBuilder, BuildsGlobalAndGroupPlans) {
  TempFile scheme(".scheme.csv");
  TempFile csv(".csv");
  TempFile isq(".isq");
  scheme.Write("id,int32,\n");
  csv.Write("1\n1\n2\n");
  ConvertCsvToIsq(csv.String(), scheme.String(), isq.String());

  {
    IsqReader reader(isq.String());
    QuerySpec spec;
    spec.scan_cols = {0};
    spec.result_kind = QuerySpec::ResultKind::kGlobalAggr;
    spec.aggrs = {Count()};
    spec.aggr_exprs = {Col(0)};
    Batch result = BuildPlan(std::move(reader), std::move(spec))->Next();
    EXPECT_EQ(ColValues<i64>(result[0]), (std::vector<i64>{3}));
  }
  {
    IsqReader reader(isq.String());
    QuerySpec spec;
    spec.scan_cols = {0};
    spec.result_kind = QuerySpec::ResultKind::kGroupBy;
    spec.group_exprs = {Col(0)};
    spec.aggrs = {Count()};
    spec.aggr_exprs = {Col(0)};
    Batch result = BuildPlan(std::move(reader), std::move(spec))->Next();
    EXPECT_EQ(result.CntRows(), 2);
    std::map<i32, i64> groups;
    for (ui64 i = 0; i < result.CntRows(); ++i) {
      groups[static_cast<const Column<i32> *>(result[0].get())->At(i)] =
          static_cast<const Column<i64> *>(result[1].get())->At(i);
    }
    EXPECT_EQ(groups, (std::map<i32, i64>{{1, 2}, {2, 1}}));
  }
}

TEST(QueryBuilder, BuildsScanAllPostFilterAndLimitedOrderPlan) {
  TempFile scheme(".scheme.csv");
  TempFile csv(".csv");
  TempFile isq(".isq");
  scheme.Write("id,int32,\nname,string,\n");
  csv.Write("4,d\n1,a\n3,c\n2,b\n");
  ConvertCsvToIsq(csv.String(), scheme.String(), isq.String());

  QuerySpec spec;
  spec.scan_all = true;
  spec.post_filter = Gt(Col(0), Val<i32>(1));
  spec.order_by = {{0, true}};
  spec.order_limit = 1;
  spec.order_offset = 1;
  spec.projection = {1};
  Batch result = BuildPlan(IsqReader(isq.String()), std::move(spec))->Next();
  EXPECT_EQ(StringValues(result[0]), (std::vector<std::string>{"c"}));
}

TEST(QueryRegistry, RejectsUnknownQueryAndBuildsKnownQuery) {
  EXPECT_EQ(BuildQueryPlan(1000, "unused.isq"), nullptr);

  TempFile scheme(".scheme.csv");
  TempFile csv(".csv");
  TempFile isq(".isq");
  scheme.Write("WatchID,int64,\n");
  csv.Write("1\n2\n3\n");
  ConvertCsvToIsq(csv.String(), scheme.String(), isq.String());
  OpPtr plan = BuildQueryPlan(0, isq.String());
  ASSERT_NE(plan, nullptr);
  EXPECT_EQ(ColValues<i64>(plan->Next()[0]), (std::vector<i64>{3}));
}
