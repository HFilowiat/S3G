// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "core/build_error.hpp"
#include <doctest/doctest.h>
#include <expected>
#include <string>

using namespace s3g;

namespace {

using s3g::at;
using s3g::BuildError;
using s3g::setPosition;
using s3g::wrapError;

TEST_CASE("BuildError::formatted with and without context") {
  BuildError bare{"leaf", {}, 0, 0, 0};
  CHECK(bare.formatted() == "leaf");

  BuildError wrapped{"leaf", "outer", 0, 0, 0};
  CHECK(wrapped.formatted() == "outer: leaf");
}

TEST_CASE("wrapError preserves position and extends context") {
  std::expected<void, BuildError> src =
      std::unexpected(BuildError{"inner", {}, 7, 2, 3});
  auto wrapped = wrapError(src, "outer");
  CHECK(wrapped.error().formatted() == "outer: inner");
  CHECK(wrapped.error().byteOffset == 7);
  CHECK(wrapped.error().line == 2);
  CHECK(wrapped.error().column == 3);
}

TEST_CASE("setPosition attaches line and column") {
  auto err = setPosition(at("boom", 5), 4, 9);
  CHECK(err.byteOffset == 5);
  CHECK(err.line == 4);
  CHECK(err.column == 9);
}

TEST_CASE("formattedWithLocation appends known line and column") {
  auto err = setPosition(at("boom", 5), 4, 9);
  CHECK(err.formattedWithLocation() == "boom (4:9)");

  BuildError plain{"boom"};
  CHECK(plain.formattedWithLocation() == "boom");
}

TEST_CASE("at sets an offset and no position") {
  auto err = at("boom", 5);
  CHECK(err.byteOffset == 5);
  CHECK(err.line == 0);
  CHECK(err.column == 0);
}

TEST_CASE("BuildError default form initialises empty positions") {
  BuildError plain{"boom"};
  CHECK(plain.formatted() == "boom");
  CHECK(plain.context.empty());
  CHECK(plain.byteOffset == 0);
  CHECK(plain.line == 0);
  CHECK(plain.column == 0);
}

} // namespace
