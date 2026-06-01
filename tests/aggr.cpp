#include <gtest/gtest.h>

#include <vector>

#include "aggr/aggr_avg.h"
#include "aggr/aggr_count.h"
#include "aggr/aggr_count_distinct.h"
#include "aggr/aggr_minmax.h"
#include "aggr/aggr_sum.h"
#include "test_util.h"

TEST(AggrCount, UpdatesMasksRowsAndClonesCleanState) {
  AggrCount count;
  count.Update(MakeCol<i32>({1, 2, 3}), Column<ui8>({1, 0, 1}));
  count.UpdateRow(MakeCol<i32>({1}), 0);
  EXPECT_EQ(ColValues<i64>(count.Result()), (std::vector<i64>{3}));
  EXPECT_EQ(ColValues<i64>(count.Clone()->Result()), (std::vector<i64>{0}));
}

TEST(AggrSum, UpdatesMasksAndRows) {
  AggrSum<i32> sum;
  ColPtr values = MakeCol<i32>({10, 20, 30});
  sum.Update(values, Column<ui8>({1, 0, 1}));
  sum.UpdateRow(values, 1);
  EXPECT_EQ(ColValues<i64>(sum.Result()), (std::vector<i64>{60}));
}

TEST(AggrAvg, UpdatesMasksRowsAndHandlesEmptyInput) {
  AggrAvg<i32> avg;
  EXPECT_EQ(ColValues<i64>(avg.Result()), (std::vector<i64>{0}));
  ColPtr values = MakeCol<i32>({10, 20, 30});
  avg.Update(values, Column<ui8>({1, 0, 1}));
  avg.UpdateRow(values, 1);
  EXPECT_EQ(ColValues<i64>(avg.Result()), (std::vector<i64>{20}));
}

TEST(AggrDistinct, SupportsNumbersAndStrings) {
  AggrCountDistinct<i32> ints;
  ColPtr int_values = MakeCol<i32>({1, 1, 2, 3});
  ints.Update(int_values, Column<ui8>({1, 0, 1, 0}));
  ints.UpdateRow(int_values, 3);
  EXPECT_EQ(ColValues<i64>(ints.Result()), (std::vector<i64>{3}));

  AggrCountDistinctString strings;
  ColPtr string_values = MakeStrings({"a", "a", "b"});
  strings.Update(string_values, Column<ui8>({1, 0, 1}));
  strings.UpdateRow(string_values, 1);
  EXPECT_EQ(ColValues<i64>(strings.Result()), (std::vector<i64>{2}));
}

TEST(AggrMinMax, SupportsNumbersMasksAndRows) {
  ColPtr values = MakeCol<i32>({10, 5, 20});
  AggrMin<i32> min;
  min.Update(values, Column<ui8>({1, 0, 1}));
  min.UpdateRow(values, 1);
  EXPECT_EQ(ColValues<i32>(min.Result()), (std::vector<i32>{5}));

  AggrMax<i32> max;
  max.Update(values, Column<ui8>({1, 1, 0}));
  max.UpdateRow(values, 2);
  EXPECT_EQ(ColValues<i32>(max.Result()), (std::vector<i32>{20}));
}

TEST(AggrMinMax, SupportsStrings) {
  ColPtr values = MakeStrings({"beta", "alpha", "gamma"});
  AggrMinString min;
  min.Update(values, Column<ui8>({1, 0, 1}));
  min.UpdateRow(values, 1);
  EXPECT_EQ(StringValues(min.Result()), (std::vector<std::string>{"alpha"}));

  AggrMaxString max;
  max.Update(values, Column<ui8>({1, 1, 0}));
  max.UpdateRow(values, 2);
  EXPECT_EQ(StringValues(max.Result()), (std::vector<std::string>{"gamma"}));
}
