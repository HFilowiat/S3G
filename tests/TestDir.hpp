// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Fifrok
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <print>
#include <string>
#include <string_view>
#include <system_error>

/// @brief Returns a unique path in the system temp directory.
/// @return A path that doesn't exist yet and is unique per call
inline std::filesystem::path uniqueTempDirectory() {
  static std::atomic<std::uint64_t> counter{0};
  const std::uint64_t sequence = counter.fetch_add(1);
  const std::uint64_t stamp = static_cast<std::uint64_t>(
      std::chrono::steady_clock::now().time_since_epoch().count());
  return std::filesystem::temp_directory_path() /
         ("s3g-test-" + std::to_string(stamp) + "-" + std::to_string(sequence));
}

/// @brief wrapper around a throwaway directory used by tests.
class TestDir {
public:
  /// @brief Creates the directory, aborting the test run on failure.
  TestDir() {
    std::error_code ec;
    std::filesystem::create_directories(mPath, ec);
    if (ec) {
      std::println(stderr, "Failed to create test directory {}: {}",
                   mPath.string(), ec.message());
      std::abort();
    }
  }

  ~TestDir() {
    std::error_code ec;
    std::filesystem::remove_all(mPath, ec);
  }

  TestDir(const TestDir &) = delete;
  TestDir &operator=(const TestDir &) = delete;

  /// @brief The root path of the throwaway directory
  [[nodiscard]] const std::filesystem::path &path() const noexcept {
    return mPath;
  }

  /// @brief Returns a path below the throwaway directory
  [[nodiscard]] std::filesystem::path file(std::string_view relative) const {
    return mPath / relative;
  }

private:
  std::filesystem::path mPath{uniqueTempDirectory()};
};

/// @brief Writes a text file, abort on fail
/// @param path Destination path
/// @param contents Text to write
inline void writeTextFile(const std::filesystem::path &path,
                          std::string_view contents) {
  std::ofstream stream(path);
  if (!stream) {
    std::println(stderr, "Failed to open {} for writing", path.string());
    std::abort();
  }
  stream << contents;
  if (!stream) {
    std::println(stderr, "Failed to write {}", path.string());
    std::abort();
  }
}

inline std::string readTextFile(const std::filesystem::path &path) {
  std::ifstream stream(path);
  return std::string(std::istreambuf_iterator<char>(stream),
                     std::istreambuf_iterator<char>());
}
