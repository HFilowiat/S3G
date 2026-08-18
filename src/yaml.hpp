// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "site.hpp"
#include <expected>
#include <string>
#include <string_view>

std::expected<SiteConfig, std::string> parseConfig(std::string_view path);
