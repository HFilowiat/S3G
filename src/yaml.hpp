// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Fifrok
#pragma once

#include <expected>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct NavLink {
  std::string text;
  std::string href;
};

struct Element {
  std::string snippet;
  std::map<std::string, std::string> values;
  std::optional<std::vector<Element>> items;
};

struct Page {
  std::string path;
  std::string title;
  std::vector<Element> elements;
};

struct SiteConfig {
  std::string title;
  std::vector<NavLink> nav;
  std::vector<Page> pages;
};

std::expected<SiteConfig, std::string> parseConfig(std::string_view path);
