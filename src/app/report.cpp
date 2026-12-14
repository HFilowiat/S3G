// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "app/report.hpp"
#include <print>
#include <string>

namespace s3g {

std::string formatLocation(std::string_view file, size_t line,
                           size_t column) {
  std::string location{file};
  if (line > 0) {
    location += ":" + std::to_string(line);
    if (column > 0) {
      location += ":" + std::to_string(column);
    }
  }
  return location;
}

std::string formatSoundness(const SoundnessWarning &warning) {
  const std::string where =
      warning.snippet.empty()
          ? std::string{"config"}
          : formatLocation(warning.snippet, warning.line, warning.column);
  std::string text = where + ": " + (warning.isSlot ? "slot '" : "value '") +
                     warning.name + "' is never " +
                     (warning.missing ? "provided" : "referenced");
  if (!warning.hint.empty()) {
    text += " (" + warning.hint + ")";
  }
  return text;
}

std::string formatPageKindCounts(const SiteGraph &graph) {
  return std::to_string(graph.count(PageKind::Standalone)) + " standalone, " +
         std::to_string(graph.count(PageKind::CollectionEntry)) +
         " collection entries, " +
         std::to_string(graph.count(PageKind::TaxonomyTerm)) +
         " taxonomy terms, " +
         std::to_string(graph.count(PageKind::Pagination)) +
         " pagination pages";
}

namespace {

struct FindingStyle {
  std::string_view indent;
  bool generate{false};
};

std::string_view severityLabel(Severity severity) {
  return severity == Severity::Error ? "error" : "warning";
}

void printHint(std::string_view indent, std::string_view hint) {
  if (!hint.empty()) {
    std::println(stderr, "{}  hint: {}", indent, hint);
  }
}

void printFindings(const AuditReport &audit, const FindingStyle &style) {
  for (const MetadataWarning &warning : audit.metadataWarnings) {
    if (style.generate) {
      std::println(stderr, "{}{}: metadata in {}: {}", style.indent,
                   severityLabel(warning.severity), warning.page,
                   warning.message);
    } else {
      std::println(stderr, "{}{}: {}: {}", style.indent,
                   severityLabel(warning.severity), warning.page,
                   warning.message);
    }
    printHint(style.indent, warning.hint);
  }

  for (const AuditWarning &warning : audit.warnings) {
    std::println(stderr, "{}warning: {}: {}", style.indent, warning.source,
                 warning.message);
    printHint(style.indent, warning.hint);
  }

  for (const std::string &orphan : audit.orphanProse) {
    std::println(stderr, "{}warning: prose file is never referenced: {}",
                 style.indent, orphan);
    printHint(style.indent, "reference it from config or delete it");
  }

  for (const LinkCheckResult &link : audit.brokenLinks) {
    if (style.generate) {
      std::println(stderr, "{}error: broken link in {}: {}", style.indent,
                   link.sourcePage, link.linkTarget);
    } else {
      std::println(stderr, "{}error: {}: broken link -> {}", style.indent,
                   link.sourcePage, link.linkTarget);
    }
    printHint(style.indent, link.hint);
  }

  for (const SoundnessWarning &warning : audit.soundnessWarnings) {
    if (style.generate) {
      std::println(stderr, "{}{}: template soundness: {}", style.indent,
                   severityLabel(warning.severity), formatSoundness(warning));
    } else {
      std::println(stderr, "{}{}: {}", style.indent,
                   severityLabel(warning.severity), formatSoundness(warning));
    }
  }

  for (const std::string &error : audit.outputErrors) {
    std::println(stderr, "{}error: {}", style.indent, error);
  }
}

} // namespace

void printAuditFindings(const AuditReport &audit) {
  printFindings(audit, FindingStyle{"    ", false});
}

void printGenerateFindings(const AuditReport &audit,
                           std::string_view previousWarning) {
  printFindings(audit, FindingStyle{"", true});
  if (!previousWarning.empty()) {
    std::println(stderr, "warning: {}", previousWarning);
  }
}

} // namespace s3g
