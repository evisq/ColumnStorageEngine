#pragma once

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <unistd.h>

#include "column/batch.h"
#include "column/column_int_dt.h"
#include "column/column_string.h"
#include "op-wrapper/op.h"

template <typename T>
std::shared_ptr<Column<T>> MakeCol(std::vector<T> values) {
  return std::make_shared<Column<T>>(std::move(values));
}

inline std::shared_ptr<ColumnString>
MakeStrings(std::vector<std::string> values) {
  std::vector<char> data;
  std::vector<ui64> offsets = {0};
  for (const std::string &value : values) {
    data.insert(data.end(), value.begin(), value.end());
    offsets.push_back(data.size());
  }
  return std::make_shared<ColumnString>(std::move(data), std::move(offsets));
}

template <typename T> std::vector<T> ColValues(const ColPtr &col) {
  const std::vector<T> &data =
      static_cast<const Column<T> *>(col.get())->Data();
  std::vector<T> result;
  result.reserve(data.size());
  for (const T &value : data) {
    result.push_back(value);
  }
  return result;
}

inline std::vector<std::string> StringValues(const ColPtr &col) {
  const auto *strings = static_cast<const ColumnString *>(col.get());
  std::vector<std::string> result;
  result.reserve(strings->Size());
  for (ui64 i = 0; i < strings->Size(); ++i) {
    result.emplace_back(strings->At(i));
  }
  return result;
}

class VectorOp : public Op {
public:
  explicit VectorOp(std::vector<Batch> batches)
      : batches_(std::move(batches)) {}

  bool HasNext() override { return index_ < batches_.size(); }

  Batch Next() override { return std::move(batches_[index_++]); }

private:
  std::vector<Batch> batches_;
  ui64 index_ = 0;
};

class TempFile {
public:
  explicit TempFile(std::string_view suffix) {
    static ui64 next_id = 0;
    path_ = std::filesystem::temp_directory_path() /
            ("column_storage_test_" + std::to_string(getpid()) + "_" +
             std::to_string(next_id++) + std::string(suffix));
  }

  ~TempFile() { std::filesystem::remove(path_); }

  const std::filesystem::path &Path() const { return path_; }

  std::string String() const { return path_.string(); }

  void Write(std::string_view value) const {
    std::ofstream out(path_);
    out << value;
  }

  std::string Read() const {
    std::ifstream in(path_);
    return {std::istreambuf_iterator<char>(in),
            std::istreambuf_iterator<char>()};
  }

private:
  std::filesystem::path path_;
};
