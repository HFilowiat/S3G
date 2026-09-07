// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "html_checker.hpp"
#include "template.hpp"
#include <cstring>
#include <map>
#include <string_view>
// NOTE: Inline functions in lexbor's headers trip -Wsign-conversion, I can't do
// anything about that, so ignore it for the whole block.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-conversion"
#include <lexbor/dom/collection.h>
#include <lexbor/dom/interfaces/element.h>
#include <lexbor/dom/interfaces/node.h>
#include <lexbor/html/interfaces/document.h>
#include <lexbor/html/parser.h>
#include <lexbor/html/tokenizer.h>
#include <lexbor/tag/const.h>
#pragma GCC diagnostic pop
#include <set>
#include <string>
#include <vector>

namespace s3g {
namespace {

std::string attributeValue(lxb_dom_element_t *element,
                           const char *attributeName) {
  size_t valueLength;
  const lxb_char_t *attributeContent = lxb_dom_element_get_attribute(
      element, reinterpret_cast<const lxb_char_t *>(attributeName),
      strlen(attributeName), &valueLength);

  if (!attributeContent) {
    return "";
  }

  return {reinterpret_cast<const char *>(attributeContent), valueLength};
}

std::string textContent(lxb_dom_node_t *node) {
  size_t contentLength;
  lxb_char_t *textBuffer = lxb_dom_node_text_content(node, &contentLength);
  std::string result(textBuffer ? reinterpret_cast<const char *>(textBuffer)
                                : "",
                     contentLength);
  if (textBuffer) {
    lxb_dom_document_destroy_text(node->owner_document, textBuffer);
  }
  return result;
}

bool hasVisibleTextContent(lxb_dom_node_t *node) {
  std::string nodeTextString = textContent(node);
  for (char character : nodeTextString) {
    if (character != ' ' && character != '\t' && character != '\n' &&
        character != '\r') {
      return true;
    }
  }
  return false;
}

/// @brief Byte offsets of every start tag, grouped by tag id in document
///        order. Built with a standalone tokenizer pass, because lexbor's
///        DOM does not expose source positions.
using TagPositions = std::map<lxb_tag_id_t, std::vector<size_t>>;

struct TokenScanContext {
  const lxb_char_t *base;
  TagPositions positions;
};

/// @brief Records a completed token's start offset when it opens a tag.
/// @param tokenizer Tokenizer invoking the callback.
/// @param token Completed token.
/// @param rawContext TokenScanContext to append to.
/// @return The token, so tokenization continues.
lxb_html_token_t *recordTokenOffset(lxb_html_tokenizer_t *tokenizer,
                                    lxb_html_token_t *token, void *rawContext) {
  (void)tokenizer;
  auto *scan = static_cast<TokenScanContext *>(rawContext);

  // NOTE: Close tags carry no markup origin of their own; text, comments and
  // doctypes land under their pseudo ids, which no rule ever queries.
  if ((token->type & LXB_HTML_TOKEN_TYPE_CLOSE) != 0) {
    return token;
  }

  scan->positions[token->tag_id].push_back(
      static_cast<size_t>(token->begin - scan->base));
  return token;
}

/// @brief Indexes the start-tag offsets of a rendered page.
/// @param html Rendered page contents.
/// @return The index, or an empty index if the tokenizer could not run.
TagPositions buildTagPositions(const std::string &html) {
  TokenScanContext scan{reinterpret_cast<const lxb_char_t *>(html.data()), {}};

  lxb_html_tokenizer_t *tokenizer = lxb_html_tokenizer_create();
  if (!tokenizer) {
    return {};
  }
  if (lxb_html_tokenizer_init(tokenizer) != LXB_STATUS_OK) {
    lxb_html_tokenizer_destroy(tokenizer);
    return {};
  }

  lxb_html_tokenizer_callback_token_done_set(tokenizer, recordTokenOffset,
                                             &scan);
  lxb_html_tokenizer_begin(tokenizer);
  lxb_html_tokenizer_chunk(tokenizer, scan.base, html.size());
  lxb_html_tokenizer_end(tokenizer);
  lxb_html_tokenizer_destroy(tokenizer);

  return std::move(scan.positions);
}

struct CheckContext {
  const std::string &pagePath;
  const std::string &html;
  const TagPositions &positions;
  std::vector<DoctorIssue> &issues;
};

/// @brief Builds a file-level issue anchored at 1:1.
/// @param context Active check context.
/// @param rule Rule identifier.
/// @param severity Issue severity.
/// @param message Description of the problem.
/// @return The issue.
DoctorIssue fileLevelIssue(const CheckContext &context, const char *rule,
                           IssueSeverity severity, const std::string &message) {
  return {context.pagePath, 1, 1, rule, severity, message};
}

/// @brief Builds an issue anchored at the given occurrence of a tag.
/// @param context Active check context.
/// @param tagId Tag whose offsets are looked up.
/// @param occurrence Zero-based document-order occurrence of the tag.
/// @param rule Rule identifier.
/// @param severity Issue severity.
/// @param message Description of the problem.
/// @return An issue with real coordinates, or a file-level fallback when
///         the offset is unknown (degenerate HTML, tokenizer failure).
DoctorIssue locatedIssue(const CheckContext &context, lxb_tag_id_t tagId,
                         size_t occurrence, const char *rule,
                         IssueSeverity severity, const std::string &message) {
  const TagPositions::const_iterator found = context.positions.find(tagId);
  if (found == context.positions.end() || occurrence >= found->second.size()) {
    return fileLevelIssue(context, rule, severity, message);
  }

  // NOTE: Lexbor's token->begin is at the tag name. Step back into the
  // opening bracket when it is directly adjacent.
  size_t offset = found->second[occurrence];
  if (offset > 0 && context.html[offset - 1] == '<') {
    --offset;
  }

  const auto [line, column] = tpl::offsetToLineCol(context.html, offset);
  return {context.pagePath, line,
          column,           rule,
          severity,         message + " (rendered output)"};
}

/// @brief Runs fn over every element of a tag name in document order,
/// passing the zero-based occurrence and the element. Owns the lexbor
/// collection for the duration of the call.
template <typename Fn>
void forEachElement(lxb_html_document_t *document, std::string_view tagName,
                    Fn &&fn) {
  lxb_dom_collection_t *collection =
      lxb_dom_collection_make(&document->dom_document, 4);
  if (!collection) {
    return;
  }
  lxb_dom_elements_by_tag_name(
      lxb_dom_interface_element(lxb_dom_interface_node(document)), collection,
      reinterpret_cast<const lxb_char_t *>(tagName.data()), tagName.size());

  const size_t count = lxb_dom_collection_length(collection);
  for (size_t index = 0; index < count; ++index) {
    fn(index, lxb_dom_collection_element(collection, index));
  }
  lxb_dom_collection_destroy(collection, true);
}

void checkHtmlLang(lxb_html_document_t *document, CheckContext &context) {
  forEachElement(document, "html", [&](size_t, lxb_dom_element_t *element) {
    if (attributeValue(element, "lang").empty()) {
      context.issues.push_back(fileLevelIssue(context, "html-lang",
                                              IssueSeverity::Error,
                                              "<html> missing lang attribute"));
    }
  });
}

void checkHeadings(lxb_html_document_t *document, CheckContext &context) {
  int lastHeadingLevel = 0;

  struct HeadingContext {
    int &lastHeadingLevel;
    CheckContext &context;
    std::map<lxb_tag_id_t, size_t> seen;
  };

  auto visitHeading = [](lxb_dom_node_t *node,
                         void *rawContext) -> lexbor_action_t {
    static_assert(LXB_TAG_H6 - LXB_TAG_H1 == 5);
    if (node->local_name < LXB_TAG_H1 || node->local_name > LXB_TAG_H6) {
      return LEXBOR_ACTION_OK;
    }
    const lxb_tag_id_t headingTag = node->local_name;

    auto *headingCtx = static_cast<HeadingContext *>(rawContext);
    const int headingLevel =
        static_cast<int>(node->local_name) - static_cast<int>(LXB_TAG_H1) + 1;
    const size_t occurrence = headingCtx->seen[headingTag]++;

    if (headingCtx->lastHeadingLevel > 0 &&
        headingLevel > headingCtx->lastHeadingLevel + 1) {
      headingCtx->context.issues.push_back(
          locatedIssue(headingCtx->context, headingTag, occurrence,
                       "heading-hierarchy", IssueSeverity::Warning,
                       "heading level skipped (h" +
                           std::to_string(headingCtx->lastHeadingLevel) +
                           " to h" + std::to_string(headingLevel) + ")"));
    }
    headingCtx->lastHeadingLevel = headingLevel;
    return LEXBOR_ACTION_OK;
  };

  HeadingContext headingContext{lastHeadingLevel, context, {}};
  lxb_dom_node_simple_walk(lxb_dom_interface_node(document), visitHeading,
                           &headingContext);
}

void checkImgAlt(lxb_html_document_t *document, CheckContext &context) {
  forEachElement(document, "img",
                 [&](size_t occurrence, lxb_dom_element_t *imageElement) {
                   if (attributeValue(imageElement, "alt").empty()) {
                     context.issues.push_back(locatedIssue(
                         context, LXB_TAG_IMG, occurrence, "img-alt",
                         IssueSeverity::Error, "<img> missing alt attribute"));
                   }
                 });
}

void checkEmptyLinks(lxb_html_document_t *document, CheckContext &context) {
  forEachElement(
      document, "a", [&](size_t occurrence, lxb_dom_element_t *anchorElement) {
        if (!hasVisibleTextContent(lxb_dom_interface_node(anchorElement))) {
          context.issues.push_back(locatedIssue(
              context, LXB_TAG_A, occurrence, "empty-link",
              IssueSeverity::Warning, "<a> element has no accessible text"));
        }
      });
}

void checkTitle(lxb_html_document_t *document, CheckContext &context) {
  size_t titleLength;
  const lxb_char_t *documentTitle =
      lxb_html_document_title(document, &titleLength);
  if (!documentTitle || titleLength == 0) {
    context.issues.push_back(fileLevelIssue(context, "missing-title",
                                            IssueSeverity::Error,
                                            "document missing <title>"));
  }
}

void checkViewport(lxb_html_document_t *document, CheckContext &context) {
  forEachElement(
      document, "meta", [&](size_t occurrence, lxb_dom_element_t *metaElement) {
        if (attributeValue(metaElement, "name") != "viewport") {
          return;
        }
        std::string viewportContent = attributeValue(metaElement, "content");
        if (viewportContent.find("user-scalable=no") != std::string::npos ||
            viewportContent.find("maximum-scale=1") != std::string::npos) {
          context.issues.push_back(locatedIssue(
              context, LXB_TAG_META, occurrence, "viewport-scaling",
              IssueSeverity::Error, "<meta viewport> disables user scaling"));
        }
      });
}

void checkInputLabels(lxb_html_document_t *document, CheckContext &context) {
  std::set<std::string> labelledIds;
  forEachElement(document, "label", [&](size_t, lxb_dom_element_t *label) {
    std::string forValue = attributeValue(label, "for");
    if (!forValue.empty()) {
      labelledIds.insert(std::move(forValue));
    }
  });

  forEachElement(
      document, "input",
      [&](size_t occurrence, lxb_dom_element_t *inputElement) {
        const std::string inputType = attributeValue(inputElement, "type");
        if (inputType == "hidden" || inputType == "submit" ||
            inputType == "reset" || inputType == "button") {
          return;
        }

        lxb_dom_node_t *ancestorNode =
            lxb_dom_node_parent(lxb_dom_interface_node(inputElement));
        while (ancestorNode) {
          if (ancestorNode->local_name == LXB_TAG_LABEL) {
            return;
          }
          ancestorNode = lxb_dom_node_parent(ancestorNode);
        }

        if (labelledIds.contains(attributeValue(inputElement, "id"))) {
          return;
        }
        context.issues.push_back(locatedIssue(
            context, LXB_TAG_INPUT, occurrence, "input-label",
            IssueSeverity::Warning, "<input> has no associated <label>"));
      });
}

void checkDuplicateIds(lxb_html_document_t *document, CheckContext &context) {
  lxb_dom_node_t *rootNode = lxb_dom_interface_node(document);
  std::set<std::string> seenIds;

  struct DuplicateIdContext {
    CheckContext &context;
    std::set<std::string> &seenIds;
    std::map<lxb_tag_id_t, size_t> seenTags;
  };

  auto visitElement = [](lxb_dom_node_t *node,
                         void *rawContext) -> lexbor_action_t {
    if (node->type != LXB_DOM_NODE_TYPE_ELEMENT) {
      return LEXBOR_ACTION_OK;
    }

    auto *duplicateCtx = static_cast<DuplicateIdContext *>(rawContext);
    const size_t occurrence = duplicateCtx->seenTags[node->local_name]++;
    lxb_dom_element_t *element = lxb_dom_interface_element(node);
    size_t idLength;
    const lxb_char_t *elementId = lxb_dom_element_id(element, &idLength);
    if (!elementId || idLength == 0) {
      return LEXBOR_ACTION_OK;
    }

    std::string idString(reinterpret_cast<const char *>(elementId), idLength);
    if (!duplicateCtx->seenIds.insert(idString).second) {
      duplicateCtx->context.issues.push_back(locatedIssue(
          duplicateCtx->context, node->local_name, occurrence, "duplicate-id",
          IssueSeverity::Error, "duplicate id attribute: '" + idString + "'"));
    }
    return LEXBOR_ACTION_OK;
  };

  DuplicateIdContext duplicateIdContext{context, seenIds, {}};
  lxb_dom_node_simple_walk(rootNode, visitElement, &duplicateIdContext);
}

} // namespace

std::vector<DoctorIssue> checkAccessibility(const std::string &html,
                                            const std::string &pagePath) {
  std::vector<DoctorIssue> issues;

  if (html.empty()) {
    return issues;
  }

  lxb_html_document_t *document = lxb_html_document_create();
  if (!document) {
    return issues;
  }

  lxb_status_t parseStatus = lxb_html_document_parse(
      document, reinterpret_cast<const lxb_char_t *>(html.c_str()),
      html.size());
  if (parseStatus != LXB_STATUS_OK) {
    lxb_html_document_destroy(document);
    return issues;
  }

  TagPositions positions = buildTagPositions(html);
  CheckContext context{pagePath, html, positions, issues};

  checkHtmlLang(document, context);
  checkHeadings(document, context);
  checkImgAlt(document, context);
  checkEmptyLinks(document, context);
  checkTitle(document, context);
  checkViewport(document, context);
  checkInputLabels(document, context);
  checkDuplicateIds(document, context);

  lxb_html_document_destroy(document);
  return issues;
}

} // namespace s3g
