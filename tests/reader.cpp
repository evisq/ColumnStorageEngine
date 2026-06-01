#include <gtest/gtest.h>

#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "column/deserialize.h"
#include "reader/csv_reader.h"
#include "reader/isq_reader.h"
#include "reader/parser.h"
#include "reader/serialize.h"
#include "test_util.h"

TEST(Parser, ReadsQuotedCsvRows) {
  TempFile file(".csv");
  file.Write("alpha,\"b,b\",\"c\"\"d\"\n\"line\nbreak\",x,y\n");
  std::ifstream in(file.Path());
  VString row;
  GetLineVString(row, in);
  EXPECT_EQ(row, (VString{"alpha", "b,b", "c\"d"}));
  GetLineVString(row, in);
  EXPECT_EQ(row, (VString{"line\nbreak", "x", "y"}));
}

TEST(Parser, ParsesSchemeAndRejectsUnknownType) {
  TempFile scheme(".csv");
  scheme.Write("id,int32,\nname,string,\ntime,timestamp,\n");
  std::vector<ColScheme> parsed = ParseScheme(scheme.String());
  ASSERT_EQ(parsed.size(), 3);
  EXPECT_EQ(parsed[0].name, "id");
  EXPECT_EQ(parsed[0].type, ColType::kInt32);
  EXPECT_EQ(parsed[2].type, ColType::kDatetime);

  TempFile invalid(".csv");
  invalid.Write("id,uuid,\n");
  EXPECT_THROW(ParseScheme(invalid.String()), std::runtime_error);
  EXPECT_THROW(ParseScheme(invalid.String() + ".missing"), std::runtime_error);
}

TEST(Serialize, RejectsMalformedInteger) {
  EXPECT_THROW(SerializeInts<i32>({"12x"}), std::runtime_error);
}

TEST(Serialize, RoundTripsIntegralColumns) {
  const VString source = {"-100", "-1", "0", "1", "100"};
  for (ColType type :
       {ColType::kInt8, ColType::kInt16, ColType::kInt32, ColType::kInt64}) {
    std::vector<char> bytes = SerializeColumn(source, type);
    ColPtr col =
        DeserializeColumn(bytes.data(), bytes.size(), type, source.size());
    EXPECT_EQ(col->Size(), source.size());
  }
  std::vector<char> bytes = SerializeColumn(source, ColType::kInt64);
  EXPECT_EQ(ColValues<i64>(DeserializeColumn(bytes.data(), bytes.size(),
                                             ColType::kInt64, source.size())),
            (std::vector<i64>{-100, -1, 0, 1, 100}));
}

TEST(Serialize, RoundTripsDateAndDatetimeColumns) {
  std::vector<char> dates =
      SerializeColumn({"2024-01-02", "2025-03-04"}, ColType::kDate);
  ColPtr date_col =
      DeserializeColumn(dates.data(), dates.size(), ColType::kDate, 2);
  EXPECT_EQ(ColValues<IsqDate>(date_col),
            (std::vector<IsqDate>{{2024, 1, 2}, {2025, 3, 4}}));

  std::vector<char> datetimes = SerializeColumn(
      {"2024-01-02 03:04:05", "2025-03-04 06:07:08"}, ColType::kDatetime);
  ColPtr datetime_col = DeserializeColumn(datetimes.data(), datetimes.size(),
                                          ColType::kDatetime, 2);
  EXPECT_EQ(
      ColValues<IsqDatetime>(datetime_col),
      (std::vector<IsqDatetime>{{2024, 1, 2, 3, 4, 5}, {2025, 3, 4, 6, 7, 8}}));
}

TEST(Serialize, RejectsWrongRawDateSizes) {
  const IsqDate date{2024, 1, 2};
  EXPECT_THROW(DeserializeColumn(reinterpret_cast<const char *>(&date),
                                 sizeof(date) - 1, ColType::kDate, 1),
               std::runtime_error);
  const IsqDatetime datetime{2024, 1, 2, 3, 4, 5};
  EXPECT_THROW(DeserializeColumn(reinterpret_cast<const char *>(&datetime),
                                 sizeof(datetime) - 1, ColType::kDatetime, 1),
               std::runtime_error);
}

TEST(Serialize, UsesDictionaryForRepeatedStrings) {
  VString source = {"alpha", "", "alpha", "beta", "alpha", "beta"};
  std::vector<char> bytes = SerializeColumn(source, ColType::kString);
  ASSERT_FALSE(bytes.empty());
  EXPECT_EQ(static_cast<ui8>(bytes[0]), 1);
  EXPECT_EQ(StringValues(DeserializeColumn(bytes.data(), bytes.size(),
                                           ColType::kString, source.size())),
            source);
}

TEST(Serialize, FallsBackToRawStrings) {
  VString source;
  for (ui32 i = 0; i < 9000; ++i) {
    source.push_back(std::to_string(i));
  }
  std::vector<char> bytes = SerializeColumn(source, ColType::kString);
  ASSERT_FALSE(bytes.empty());
  EXPECT_EQ(static_cast<ui8>(bytes[0]), 0);
  EXPECT_EQ(StringValues(DeserializeColumn(bytes.data(), bytes.size(),
                                           ColType::kString, source.size())),
            source);
}

TEST(Serialize, RejectsMalformedCompressedString) {
  std::vector<char> bytes = SerializeColumn({"a", "a"}, ColType::kString);
  bytes[0] = 2;
  EXPECT_THROW(
      DeserializeColumn(bytes.data(), bytes.size(), ColType::kString, 2),
      std::runtime_error);
}

TEST(CsvReader, ConvertsAndReadsIsqFile) {
  TempFile scheme(".scheme.csv");
  TempFile csv(".csv");
  TempFile isq(".isq");
  scheme.Write("id,int32,\nname,string,\ndate,date,\ntime,datetime,\n");
  csv.Write("1,alpha,2024-01-02,2024-01-02 03:04:05\n"
            "-2,beta,2025-03-04,2025-03-04 06:07:08\n");
  ConvertCsvToIsq(csv.String(), scheme.String(), isq.String());

  IsqReader reader(isq.String());
  ASSERT_EQ(reader.GetScheme().size(), 4);
  EXPECT_EQ(reader.GetScheme()[1].name, "name");
  EXPECT_EQ(reader.NumBatches(), 1);
  ASSERT_TRUE(reader.HasNext());
  Batch batch = reader.Next();
  EXPECT_EQ(ColValues<i32>(batch[0]), (std::vector<i32>{1, -2}));
  EXPECT_EQ(StringValues(batch[1]),
            (std::vector<std::string>{"alpha", "beta"}));
  EXPECT_FALSE(reader.HasNext());
  reader.Reset();
  EXPECT_TRUE(reader.HasNext());
}

TEST(IsqReader, SelectsColumnsInRequestedOrder) {
  TempFile scheme(".scheme.csv");
  TempFile csv(".csv");
  TempFile isq(".isq");
  scheme.Write("id,int32,\nname,string,\n");
  csv.Write("1,alpha\n2,beta\n");
  ConvertCsvToIsq(csv.String(), scheme.String(), isq.String());

  IsqReader reader(isq.String());
  reader.SelectColumns({1, 0});
  ASSERT_EQ(reader.GetScheme().size(), 2);
  EXPECT_EQ(reader.GetScheme()[0].name, "name");
  Batch batch = reader.Next();
  EXPECT_EQ(StringValues(batch[0]),
            (std::vector<std::string>{"alpha", "beta"}));
  EXPECT_EQ(ColValues<i32>(batch[1]), (std::vector<i32>{1, 2}));
  EXPECT_FALSE(reader.HasNext());
  EXPECT_THROW(reader.Next(), std::runtime_error);

  IsqReader invalid_reader(isq.String());
  EXPECT_THROW(invalid_reader.SelectColumns({2}), std::runtime_error);
}
