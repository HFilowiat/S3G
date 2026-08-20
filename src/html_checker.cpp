// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "html_checker.hpp"
#include <cstring>
#include <lexbor/dom/collection.h>
#include <lexbor/dom/interfaces/element.h>
#include <lexbor/dom/interfaces/node.h>
#include <lexbor/html/interfaces/document.h>
#include <lexbor/html/parser.h>
#include <lexbor/tag/const.h>
#include <set>
#include <string>
#include <vector>

namespace {

std::string attributeValue(lxb_dom_element_t *element, const char *attributeName) {
  size_t valueLength;
  const lxb_char_t *attributeContent = lxb_dom_element_get_attribute(
      element,
      reinterpret_cast<const lxb_char_t *>(attributeName),
      strlen(attributeName),
      &valueLength);

  if (!attributeContent) {
    return "";
  }

  return {reinterpret_cast<const char *>(attributeContent), valueLength};
}

std::string textContent(lxb_dom_node_t *node) {
  size_t contentLength;
  lxb_char_t *textBuffer = lxb_dom_node_text_content(node, &contentLength);
  std::string result(
      textBuffer ? reinterpret_cast<const char *>(textBuffer) : "",
      contentLength);
  if (textBuffer) {
    lxb_dom_document_destroy_text(node->owner_document, textBuffer);
  }
  return result;
}

bool hasVisibleTextContent(lxb_dom_node_t *node) {
  std::string nodeTextString = textContent(node);
  for (char character : nodeTextString) {
    if (character != ' ' && character != '\t' &&
        character != '\n' && character != '\r') {
      return true;
    }
  }
  return false;
}

struct CheckContext {
  const std::string &pagePath;
  std::vector<DoctorIssue> &issues;
};

void checkHtmlLang(lxb_html_document_t *document, CheckContext &context) {
  lxb_dom_node_t *rootNode = lxb_dom_interface_node(document);
  lxb_dom_collection_t *htmlElementCollection =
      lxb_dom_collection_make(&document->dom_document, 1);
  lxb_dom_elements_by_tag_name(
      lxb_dom_interface_element(rootNode),
      htmlElementCollection,
      reinterpret_cast<const lxb_char_t *>("html"), 4);

  if (lxb_dom_collection_length(htmlElementCollection) == 0) {
    lxb_dom_collection_destroy(htmlElementCollection, true);
    return;
  }

  lxb_dom_element_t *htmlElement =
      lxb_dom_collection_element(htmlElementCollection, 0);
  if (attributeValue(htmlElement, "lang").empty()) {
    context.issues.push_back({context.pagePath, 0, 0, "html-lang",
                              IssueSeverity::Error,
                              "<html> missing lang attribute"});
  }
  lxb_dom_collection_destroy(htmlElementCollection, true);
}

void checkHeadings(lxb_html_document_t *document,
                   const std::string &pagePath,
                   std::vector<DoctorIssue> &issues) {
  int lastHeadingLevel = 0;

  struct HeadingContext {
    int &lastHeadingLevel;
    const std::string &pagePath;
    std::vector<DoctorIssue> &issues;
  };

  auto visitHeading = [](lxb_dom_node_t *node,
                         void *rawContext) -> lexbor_action_t {
    int headingLevel = 0;
    switch (node->local_name) {
    case LXB_TAG_H1:
      headingLevel = 1;
      break;
    case LXB_TAG_H2:
      headingLevel = 2;
      break;
    case LXB_TAG_H3:
      headingLevel = 3;
      break;
    case LXB_TAG_H4:
      headingLevel = 4;
      break;
    case LXB_TAG_H5:
      headingLevel = 5;
      break;
    case LXB_TAG_H6:
      headingLevel = 6;
      break;
    default:
      return LEXBOR_ACTION_OK;
    }

    auto *headingCtx = static_cast<HeadingContext *>(rawContext);

    if (headingCtx->lastHeadingLevel > 0 &&
        headingLevel > headingCtx->lastHeadingLevel + 1) {
      headingCtx->issues.push_back(
          {headingCtx->pagePath, 0, 0, "heading-hierarchy",
           IssueSeverity::Warning,
           "heading level skipped (h" +
               std::to_string(headingCtx->lastHeadingLevel) + " to h" +
               std::to_string(headingLevel) + ")"});
    }
    headingCtx->lastHeadingLevel = headingLevel;
    return LEXBOR_ACTION_OK;
  };

  HeadingContext headingContext{lastHeadingLevel, pagePath, issues};
  lxb_dom_node_simple_walk(
      lxb_dom_interface_node(document), visitHeading, &headingContext);
}

void checkImgAlt(lxb_html_document_t *document, CheckContext &context) {
  lxb_dom_node_t *rootNode = lxb_dom_interface_node(document);
  lxb_dom_collection_t *imgElementCollection =
      lxb_dom_collection_make(&document->dom_document, 4);
  lxb_dom_elements_by_tag_name(
      lxb_dom_interface_element(rootNode),
      imgElementCollection,
      reinterpret_cast<const lxb_char_t *>("img"), 3);

  size_t imgElementCount = lxb_dom_collection_length(imgElementCollection);
  for (size_t elementIndex = 0; elementIndex < imgElementCount;
       ++elementIndex) {
    lxb_dom_element_t *imageElement =
        lxb_dom_collection_element(imgElementCollection, elementIndex);
    if (attributeValue(imageElement, "alt").empty()) {
      context.issues.push_back({context.pagePath, 0, 0, "img-alt",
                                IssueSeverity::Error,
                                "<img> missing alt attribute"});
    }
  }
  lxb_dom_collection_destroy(imgElementCollection, true);
}

void checkEmptyLinks(lxb_html_document_t *document, CheckContext &context) {
  lxb_dom_node_t *rootNode = lxb_dom_interface_node(document);
  lxb_dom_collection_t *anchorElementCollection =
      lxb_dom_collection_make(&document->dom_document, 4);
  lxb_dom_elements_by_tag_name(
      lxb_dom_interface_element(rootNode),
      anchorElementCollection,
      reinterpret_cast<const lxb_char_t *>("a"), 1);

  size_t anchorElementCount =
      lxb_dom_collection_length(anchorElementCollection);
  for (size_t elementIndex = 0; elementIndex < anchorElementCount;
       ++elementIndex) {
    lxb_dom_node_t *anchorNode = lxb_dom_interface_node(
        lxb_dom_collection_element(anchorElementCollection, elementIndex));
    if (!hasVisibleTextContent(anchorNode)) {
      context.issues.push_back({context.pagePath, 0, 0, "empty-link",
                                IssueSeverity::Warning,
                                "<a> element has no accessible text"});
    }
  }
  lxb_dom_collection_destroy(anchorElementCollection, true);
}

void checkTitle(lxb_html_document_t *document, CheckContext &context) {
  size_t titleLength;
  const lxb_char_t *documentTitle =
      lxb_html_document_title(document, &titleLength);
  if (!documentTitle || titleLength == 0) {
    context.issues.push_back({context.pagePath, 0, 0, "missing-title",
                              IssueSeverity::Error,
                              "document missing <title>"});
  }
}

void checkViewport(lxb_html_document_t *document, CheckContext &context) {
  lxb_dom_node_t *rootNode = lxb_dom_interface_node(document);
  lxb_dom_collection_t *metaElementCollection =
      lxb_dom_collection_make(&document->dom_document, 1);
  lxb_dom_elements_by_tag_name(
      lxb_dom_interface_element(rootNode),
      metaElementCollection,
      reinterpret_cast<const lxb_char_t *>("meta"), 4);

  size_t metaElementCount =
      lxb_dom_collection_length(metaElementCollection);
  for (size_t elementIndex = 0; elementIndex < metaElementCount;
       ++elementIndex) {
    lxb_dom_element_t *metaElement =
        lxb_dom_collection_element(metaElementCollection, elementIndex);
    if (attributeValue(metaElement, "name") != "viewport") {
      continue;
    }
    std::string viewportContent = attributeValue(metaElement, "content");
    if (viewportContent.find("user-scalable=no") != std::string::npos ||
        viewportContent.find("maximum-scale=1") != std::string::npos ||
        viewportContent.find("maximum-scale=1.0") != std::string::npos) {
      context.issues.push_back({context.pagePath, 0, 0, "viewport-scaling",
                                IssueSeverity::Error,
                                "<meta viewport> disables user scaling"});
    }
  }
  lxb_dom_collection_destroy(metaElementCollection, true);
}

void checkInputLabels(lxb_html_document_t *document, CheckContext &context) {
  lxb_dom_node_t *rootNode = lxb_dom_interface_node(document);
  lxb_dom_collection_t *inputElementCollection =
      lxb_dom_collection_make(&document->dom_document, 4);
  lxb_dom_elements_by_tag_name(
      lxb_dom_interface_element(rootNode),
      inputElementCollection,
      reinterpret_cast<const lxb_char_t *>("input"), 5);

  size_t inputElementCount =
      lxb_dom_collection_length(inputElementCollection);
  for (size_t elementIndex = 0; elementIndex < inputElementCount;
       ++elementIndex) {
    lxb_dom_element_t *inputElement =
        lxb_dom_collection_element(inputElementCollection, elementIndex);
    std::string inputType = attributeValue(inputElement, "type");
    if (inputType == "hidden" || inputType == "submit" ||
        inputType == "reset" || inputType == "button") {
      continue;
    }

    lxb_dom_node_t *ancestorNode =
        lxb_dom_node_parent(lxb_dom_interface_node(inputElement));
    bool hasAssociatedLabel = false;
    while (ancestorNode) {
      if (ancestorNode->local_name == LXB_TAG_LABEL) {
        hasAssociatedLabel = true;
        break;
      }
      ancestorNode = lxb_dom_node_parent(ancestorNode);
    }
    if (hasAssociatedLabel) {
      continue;
    }

    std::string inputId = attributeValue(inputElement, "id");
    if (!inputId.empty()) {
      lxb_dom_collection_t *labelElementCollection =
          lxb_dom_collection_make(&document->dom_document, 1);
      lxb_dom_elements_by_tag_name(
          lxb_dom_interface_element(rootNode),
          labelElementCollection,
          reinterpret_cast<const lxb_char_t *>("label"), 5);

      size_t labelElementCount =
          lxb_dom_collection_length(labelElementCollection);
      for (size_t labelIndex = 0; labelIndex < labelElementCount;
           ++labelIndex) {
        lxb_dom_element_t *labelElement =
            lxb_dom_collection_element(labelElementCollection, labelIndex);
        if (attributeValue(labelElement, "for") == inputId) {
          hasAssociatedLabel = true;
          break;
        }
      }
      lxb_dom_collection_destroy(labelElementCollection, true);
    }

    if (!hasAssociatedLabel) {
      context.issues.push_back({context.pagePath, 0, 0, "input-label",
                                IssueSeverity::Warning,
                                "<input> has no associated <label>"});
    }
  }
  lxb_dom_collection_destroy(inputElementCollection, true);
}

void checkDuplicateIds(lxb_html_document_t *document, CheckContext &context) {
  lxb_dom_node_t *rootNode = lxb_dom_interface_node(document);
  std::set<std::string> seenIds;

  struct DuplicateIdContext {
    const std::string &pagePath;
    std::vector<DoctorIssue> &issues;
    std::set<std::string> &seenIds;
  };

  auto visitElement = [](lxb_dom_node_t *node,
                         void *rawContext) -> lexbor_action_t {
    if (node->type != LXB_DOM_NODE_TYPE_ELEMENT) {
      return LEXBOR_ACTION_OK;
    }

    auto *duplicateCtx = static_cast<DuplicateIdContext *>(rawContext);
    lxb_dom_element_t *element = lxb_dom_interface_element(node);
    size_t idLength;
    const lxb_char_t *elementId = lxb_dom_element_id(element, &idLength);
    if (!elementId || idLength == 0) {
      return LEXBOR_ACTION_OK;
    }

    std::string idString(
        reinterpret_cast<const char *>(elementId), idLength);
    if (!duplicateCtx->seenIds.insert(idString).second) {
      duplicateCtx->issues.push_back(
          {duplicateCtx->pagePath, 0, 0, "duplicate-id",
           IssueSeverity::Error,
           "duplicate id attribute: '" + idString + "'"});
    }
    return LEXBOR_ACTION_OK;
  };

  DuplicateIdContext duplicateIdContext{context.pagePath, context.issues,
                                       seenIds};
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
      document,
      reinterpret_cast<const lxb_char_t *>(html.c_str()),
      html.size());
  if (parseStatus != LXB_STATUS_OK) {
    lxb_html_document_destroy(document);
    return issues;
  }

  CheckContext context{pagePath, issues};

  checkHtmlLang(document, context);
  checkHeadings(document, pagePath, issues);
  checkImgAlt(document, context);
  checkEmptyLinks(document, context);
  checkTitle(document, context);
  checkViewport(document, context);
  checkInputLabels(document, context);
  checkDuplicateIds(document, context);

  lxb_html_document_destroy(document);
  return issues;
}
