// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include "config/graph.hpp"
#include "config/site.hpp"
#include <cstddef>
#include <string>
#include <string_view>

namespace s3g {

/// @brief Formats "path:line:column", omitting unknown coordinates.
/// @param file Path or snippet stem.
/// @param line One-based line, 0 when unknown.
/// @param column One-based column, 0 when unknown.
/// @return The formatted location string.
std::string formatLocation(std::string_view file, size_t line, size_t column);

/// @brief Formats one template soundness finding for display.
/// @param warning Finding to format.
/// @return "snippet:L:C"/"config" plus the finding sentence and any hint.
std::string formatSoundness(const SoundnessWarning &warning);

/// @brief Formats one count per page kind for progress output.
/// @param graph Prepared site graph.
/// @return A stable "N standalone, N collection entries, ..." summary.
std::string formatPageKindCounts(const SiteGraph &graph);

/// @brief Prints every finding from an audit run.
/// @param audit Audit report to print.
void printAuditFindings(const AuditReport &audit);

/// @brief Prints every warning from a normal generate run.
/// @param audit Config/template findings.
/// @param previousWarning Manifest read warning, empty when none.
void printGenerateFindings(const AuditReport &audit,
                           std::string_view previousWarning);

} // namespace s3g
