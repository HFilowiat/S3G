// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Fifrok
#pragma once

#include <map>
#include <optional>
#include <string>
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
  std::string date;
  std::string description;
  std::vector<Element> elements;
};

struct SiteConfig {
  std::string title;
  std::string url;
  std::vector<NavLink> nav;
  std::vector<Page> pages;
};
