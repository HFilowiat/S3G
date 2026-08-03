#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct listItem {
  std::string title;
  std::optional<std::string> link;
  std::optional<std::string> image;
  std::optional<std::string> description;
  std::vector<std::string> tags;
};

std::vector<listItem> readYaml(std::string_view projectListPath);
