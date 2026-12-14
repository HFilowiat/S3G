// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "core/escape.hpp"

namespace s3g {
namespace detail {

void escapeHtml(std::string_view in, std::string &out) {
  out.reserve(out.size() + in.size());
  for (const char c : in) {
    switch (c) {
    case '&':
      out += "&amp;";
      break;
    case '<':
      out += "&lt;";
      break;
    case '>':
      out += "&gt;";
      break;
    case '"':
      out += "&quot;";
      break;
    case '\'':
      out += "&#39;";
      break;
    default:
      out += c;
      break;
    }
  }
}

std::string escapeHtml(std::string_view in) {
  std::string out;
  escapeHtml(in, out);
  return out;
}

std::string jsonEscape(std::string_view input) {
  std::string out;
  out.reserve(input.size());
  constexpr char hex[] = "0123456789abcdef";
  for (const char c : input) {
    switch (c) {
    case '"':
      out += "\\\"";
      break;
    case '\\':
      out += "\\\\";
      break;
    case '\n':
      out += "\\n";
      break;
    case '\r':
      out += "\\r";
      break;
    case '\t':
      out += "\\t";
      break;
      // NOTE: Characters that could terminate a <script> block or form
      // HTML when the JSON is embedded in a page.
    case '<':
      out += "\\u003c";
      break;
    case '>':
      out += "\\u003e";
      break;
    case '&':
      out += "\\u0026";
      break;
    default:
      if (static_cast<unsigned char>(c) < 0x20) {
        const unsigned value = static_cast<unsigned char>(c);
        out += "\\u00";
        out += hex[(value >> 4U) & 0xFu];
        out += hex[value & 0xFu];
      } else {
        out += c;
      }
      break;
    }
  }
  return out;
}

} // namespace detail
} // namespace s3g
