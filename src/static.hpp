// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#pragma once

#include "build_error.hpp"
#include <expected>
#include <filesystem>

namespace s3g {

///@brief Copies the static assets directory directly into the output directory
///@param sourceDirectory Dir to copy from
///@param outputDirectory Destination directory (created by writeRenderedPages)
///@return Nothing on success, or the reason for failure
std::expected<void, BuildError>
copyStatic(const std::filesystem::path &sourceDirectory,
           const std::filesystem::path &outputDirectory);

} // namespace s3g
