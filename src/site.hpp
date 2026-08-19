// SPDX-License-Identifier: MIT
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

struct ListEntry {
  std::string name;
  std::map<std::string, std::string> data;
};

struct Element {
  std::string snippet;
  std::map<std::string, std::string> values;
  std::optional<std::vector<Element>> items;
  std::optional<std::map<std::string, std::vector<ListEntry>>> lists;
  std::optional<std::string> from;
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
  bool jsonLd{false};
  bool openGraph{false};
};
