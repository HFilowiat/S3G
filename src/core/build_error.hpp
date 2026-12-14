// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#pragma once

#include <cstddef>
#include <expected>
#include <string>
#include <utility>

namespace s3g {

/// @brief Structured build failure. Carries a human-readable leaf reason, an
/// optional contextual prefix, and a source position. The byte offset is
/// recorded as soon as it is known; line/column are filled in only at the
/// boundary that still owns the owning text, so conversion happens once.
///
/// Construction forms, in increasing position fidelity:
///   - `BuildError{"message"}` plain reason, no source position;
///   - `at("message", byteOffset)` when the byte offset is known while the
///     owning text is still in scope;
///   - `setPosition(error, line, column)` to fill in line/column at the
///     boundary that still has the source text.
struct BuildError {
  std::string message;   ///< Leaf failure reason.
  std::string context{}; ///< Where it happened; empty at the root.
  size_t byteOffset = 0; ///< 0 when unknown
  size_t line = 0;       ///< 1-based line, 0 when unknown.
  size_t column = 0;     ///< 1-based column, 0 when unknown.

  /// @brief Full display string: "context: message", or just message when no
  /// context is attached.
  std::string formatted() const {
    return context.empty() ? message : context + ": " + message;
  }

  /// @brief Display string with a line/column suffix when known.
  /// @return "context: message (line:column)", or formatted() without position.
  std::string formattedWithLocation() const {
    std::string text = formatted();
    if (line > 0) {
      text += " (" + std::to_string(line);
      if (column > 0) {
        text += ":" + std::to_string(column);
      }
      text += ")";
    }
    return text;
  }
};

/// @brief Creates a BuildError carrying a source byte offset. Used where text
/// is still in scope; position-dependent display is added later at the
/// boundary via setPosition when the owning source is available.
inline BuildError at(std::string message, size_t byteOffset) {
  return {std::move(message), {}, byteOffset, 0, 0};
}

/// @brief Records line/column on a BuildError at the boundary where the
/// owning source text is still in scope. Returns the error for direct use.
inline BuildError setPosition(BuildError error, size_t line, size_t column) {
  error.line = line;
  error.column = column;
  return error;
}

/// @brief Propagates a failed expected back one level, attaching context that
/// describes where the call happened. Nested contexts are folded into the
/// message so the final display reads "outer: inner: leaf reason".
template <typename T>
std::unexpected<BuildError> wrapError(const std::expected<T, BuildError> &src,
                                      std::string context) {
  return std::unexpected<BuildError>{
      {src.error().formatted(), std::move(context), src.error().byteOffset,
       src.error().line, src.error().column}};
}

} // namespace s3g
