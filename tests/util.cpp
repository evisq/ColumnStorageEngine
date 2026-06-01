#include <gtest/gtest.h>

#include <fstream>
#include <limits>
#include <stdexcept>
#include <vector>

#include "test_util.h"
#include "util/bitpack.h"
#include "util/integral_compression.h"
#include "util/stream.h"

using namespace isq_compress;

template <typename U>
void ExpectBitPackRoundTrip(const std::vector<U> &values, ui8 bits) {
  std::vector<char> bytes = BitPackUnsigned(values, bits);
  EXPECT_EQ(BitUnpackUnsigned<U>(bytes.data(), bytes.size(), bits), values);
}

template <typename T>
void ExpectIntegralRoundTrip(const std::vector<T> &values) {
  std::vector<char> bytes = SerializeIntegralVector(values);
  EXPECT_EQ(DeserializeIntegralVector<T>(bytes.data(), bytes.size()), values);
}

TEST(BitPack, HandlesEmptyAndZeroValues) {
  ExpectBitPackRoundTrip<ui32>({}, 0);
  ExpectBitPackRoundTrip<ui32>({0, 0, 0}, 0);
  EXPECT_EQ(BitPackUnsigned(std::vector<ui32>{0, 0, 0}, 0).size(),
            sizeof(ui64));
}

TEST(BitPack, HandlesWordBoundariesAndMaximumWidth) {
  ExpectBitPackRoundTrip<ui8>({0, 1, 1, 0, 1, 0, 1, 1, 0}, 1);
  ExpectBitPackRoundTrip<ui16>({511, 1, 256, 17, 3, 400}, 9);
  ExpectBitPackRoundTrip<ui64>({0, (ui64{1} << 62) - 1, ui64{1} << 62}, 63);
  ExpectBitPackRoundTrip<ui64>(
      {0, 1, std::numeric_limits<ui64>::max(), ui64{1} << 63}, 64);
}

TEST(BitPack, RejectsInvalidInput) {
  EXPECT_THROW(BitPackUnsigned(std::vector<ui8>{2}, 1), std::runtime_error);
  EXPECT_THROW(BitPackUnsigned(std::vector<ui8>{1}, 9), std::runtime_error);
  EXPECT_THROW(BitUnpackUnsigned<ui8>("", 0, 0), std::runtime_error);
  std::vector<char> bytes = BitPackUnsigned(std::vector<ui8>{1}, 1);
  bytes.push_back(0);
  EXPECT_THROW(BitUnpackUnsigned<ui8>(bytes.data(), bytes.size(), 1),
               std::runtime_error);
}

TEST(IntegralCompression, ZigZagHasExpectedMapping) {
  EXPECT_EQ(ZigZagEncode<i32>(0), 0U);
  EXPECT_EQ(ZigZagEncode<i32>(-1), 1U);
  EXPECT_EQ(ZigZagEncode<i32>(1), 2U);
  EXPECT_EQ(ZigZagEncode<i32>(-2), 3U);
  EXPECT_EQ(ZigZagEncode<i32>(2), 4U);
  EXPECT_EQ(ZigZagDecode<i32>(3), -2);
}

TEST(IntegralCompression, RoundTripsIntegralTypes) {
  ExpectIntegralRoundTrip<i8>({std::numeric_limits<i8>::min(), -1, 0, 1,
                               std::numeric_limits<i8>::max()});
  ExpectIntegralRoundTrip<i16>({std::numeric_limits<i16>::min(), -1, 0, 1,
                                std::numeric_limits<i16>::max()});
  ExpectIntegralRoundTrip<i32>({std::numeric_limits<i32>::min(), -1, 0, 1,
                                std::numeric_limits<i32>::max()});
  ExpectIntegralRoundTrip<i64>({std::numeric_limits<i64>::min(), -1, 0, 1,
                                std::numeric_limits<i64>::max()});
  ExpectIntegralRoundTrip<ui64>(
      {0, 1, ui64{1} << 63, std::numeric_limits<ui64>::max()});
}

TEST(IntegralCompression, RejectsMalformedData) {
  EXPECT_THROW(DeserializeIntegralVector<i32>("", 0), std::runtime_error);
  std::vector<char> bytes = SerializeIntegralVector(std::vector<i32>{1, 2});
  bytes[0] = 33;
  EXPECT_THROW(DeserializeIntegralVector<i32>(bytes.data(), bytes.size()),
               std::runtime_error);
}

TEST(Stream, WritesAndReadsPodValues) {
  TempFile file(".bin");
  {
    std::ofstream out(file.Path(), std::ios::binary);
    Put(out, ui16{17});
    Put(out, i64{-123});
  }
  {
    std::ifstream in(file.Path(), std::ios::binary);
    EXPECT_EQ(Get<ui16>(in), 17);
    EXPECT_EQ(Get<i64>(in), -123);
  }
}
