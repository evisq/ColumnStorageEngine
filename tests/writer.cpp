#include <gtest/gtest.h>

#include <string>

#include "test_util.h"
#include "writer/writer.h"

TEST(Writer, WritesTypesMasksAndEscapedStrings) {
  TempFile file(".csv");
  {
    Writer writer(file.String());
    Batch batch(
        {MakeCol<i8>({-1, 2}), MakeCol<IsqDate>({{2024, 1, 2}, {2025, 3, 4}}),
         MakeCol<IsqDatetime>({{2024, 1, 2, 3, 4, 5}, {2025, 3, 4, 6, 7, 8}}),
         MakeStrings({"a,\"b\"", "skip"})},
        {1, 0}, 2);
    writer.ExecBatchCsv(batch);
  }
  EXPECT_EQ(file.Read(), "-1,2024-01-02,2024-01-02 03:04:05,\"a,\"\"b\"\"\"\n");
}

TEST(Writer, IgnoresEmptyBatches) {
  TempFile file(".csv");
  {
    Writer writer(file.String());
    writer.ExecBatchCsv(Batch({}, 0));
    writer.ExecBatchCsv(Batch({}, 3));
  }
  EXPECT_TRUE(file.Read().empty());
}
