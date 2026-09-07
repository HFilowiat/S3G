// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "build_error.hpp"
#include "site.hpp"
#include <expected>
#include <string_view>

namespace s3g {

std::expected<SiteConfig, BuildError> parseConfig(std::string_view path);

} // namespace s3g
