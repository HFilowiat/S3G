#include "yaml.hpp"
#include <glaze/core/context.hpp>
#include <glaze/yaml.hpp>
#include <print>

std::vector<listItem> readYaml(std::string_view projectListPath) {
  std::vector<listItem> items;
  std::string buffer;
  glz::error_ctx ec = glz::read_file_yaml(items, projectListPath, buffer);
  if (ec) {
    std::println(stderr, "Failed to parse {}: {}", projectListPath,
                 glz::format_error(ec, buffer));
    return {};
  }
  return items;
};
