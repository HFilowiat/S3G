// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok

#include "core/build_error.hpp"
#include "render/template.hpp"
#include <doctest/doctest.h>
#include <expected>
#include <map>
#include <string>
#include <utility>
#include <vector>

using namespace s3g;

namespace {

std::expected<std::map<std::string, std::vector<s3g::tpl::Node>>, s3g::BuildError>
compile(std::map<std::string, std::string> texts) {
  std::map<std::string, std::vector<s3g::tpl::Node>> snippets;

  for (const std::pair<const std::string, std::string> &entry : texts) {

    const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
        s3g::tpl::parseTemplate(entry.second);

    if (!parsed) {
      return std::unexpected(parsed.error());
    }

    snippets[entry.first] = *parsed;
  }
  return snippets;
}

std::expected<std::string, s3g::BuildError>
renderText(const std::string &text, const s3g::tpl::Frame &frame,
           const std::map<std::string, std::vector<s3g::tpl::Node>> &snippets) {
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
      s3g::tpl::parseTemplate(text);
  if (!parsed) {
    return std::unexpected(parsed.error());
  }
  std::string out;
  const std::expected<void, s3g::BuildError> result =
      s3g::tpl::renderTemplate(*parsed, frame, snippets, out);
  if (!result) {
    return std::unexpected(result.error());
  }
  return out;
}

s3g::tpl::Frame frameWith(std::string name) {
  s3g::tpl::Frame frame;
  frame.snippet = std::move(name);
  return frame;
}

} // namespace

TEST_CASE("renderTemplate records resolution events") {
  const std::expected<std::map<std::string, std::vector<s3g::tpl::Node>>,
                      s3g::BuildError>
      snippets = compile({{"page",
                           "{{a}}{{ghost}}{{slot body}}"
                           "{{#when flag}}x{{/when}}"
                           "{{#each rows}}{{label}}{{/each}}"},
                          {"card", "<div>{{label}}</div>"}});
  REQUIRE(snippets.has_value());

  s3g::tpl::Frame frame = frameWith("page");
  frame.values["a"] = "A";
  frame.values["flag"] = ""; // falsy -> when body must not render
  s3g::tpl::Frame item;
  item.values["label"] = "R";
  frame.lists["rows"].push_back(item);
  s3g::tpl::Frame card;
  card.snippet = "card"; // unresolved label inside the slot child
  frame.slots["body"].push_back(card);

  std::vector<s3g::tpl::ResolutionEvent> events;
  std::string out;
  const std::expected<void, s3g::BuildError> result = s3g::tpl::renderTemplate(
      snippets->at("page"), frame, *snippets, out, &events);
  REQUIRE(result);
  REQUIRE(events.size() == 7);

  CHECK(events[0].kind == s3g::tpl::Node::Kind::Value);
  CHECK(events[0].name == "a");
  CHECK(events[0].resolved);
  CHECK(events[0].snippet == "page");
  CHECK(events[0].byteOffset == 0);

  CHECK(events[1].name == "ghost");
  CHECK_FALSE(events[1].resolved);
  CHECK(events[1].byteOffset == 5);

  CHECK(events[2].kind == s3g::tpl::Node::Kind::Slot);
  CHECK(events[2].name == "body");
  CHECK(events[2].resolved);
  CHECK(events[2].snippet == "page");

  CHECK(events[3].kind == s3g::tpl::Node::Kind::Value);
  CHECK(events[3].name == "label");
  CHECK_FALSE(events[3].resolved);
  CHECK(events[3].snippet == "card"); // attribution follows the child frame

  CHECK(events[4].kind == s3g::tpl::Node::Kind::When);
  CHECK(events[4].name == "flag");
  CHECK(events[4].resolved); // provided-but-falsy counts as resolved
  CHECK(events[4].snippet == "page");

  CHECK(events[5].kind == s3g::tpl::Node::Kind::Each);
  CHECK(events[5].name == "rows");
  CHECK(events[5].resolved);
  CHECK(events[5].snippet == "page");

  CHECK(events[6].name == "label");
  CHECK(events[6].resolved);
  CHECK(events[6].snippet == "page"); // loop body is page.html's own nodes

  // Falsy {{#when}} renders only the else branch.
  CHECK(out.find("x") == std::string::npos);
  CHECK(out.find("R") != std::string::npos);
}

TEST_CASE("renderTemplate marks unresolved when and each") {
  const std::expected<std::map<std::string, std::vector<s3g::tpl::Node>>,
                      s3g::BuildError>
      snippets = compile(
          {{"t", "{{#when nope}}x{{/when}}{{#each missing}}y{{/each}}"}});
  REQUIRE(snippets.has_value());

  s3g::tpl::Frame frame = frameWith("t");
  std::vector<s3g::tpl::ResolutionEvent> events;
  std::string out;
  const std::expected<void, s3g::BuildError> result =
      s3g::tpl::renderTemplate(snippets->at("t"), frame, *snippets, out,
                               &events);
  REQUIRE(result);
  REQUIRE(events.size() == 2);
  CHECK(events[0].kind == s3g::tpl::Node::Kind::When);
  CHECK_FALSE(events[0].resolved);
  CHECK(events[1].kind == s3g::tpl::Node::Kind::Each);
  CHECK_FALSE(events[1].resolved);
}

TEST_CASE("parseTemplate compiles text and value nodes") {
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
      s3g::tpl::parseTemplate("a{{b}}c");

  REQUIRE(parsed.has_value());
  REQUIRE(parsed->size() == 3);

  CHECK(parsed->at(0).kind == s3g::tpl::Node::Kind::Text);
  CHECK(parsed->at(0).text == "a");

  CHECK(parsed->at(1).kind == s3g::tpl::Node::Kind::Value);
  CHECK(parsed->at(1).name == "b");

  CHECK(parsed->at(2).kind == s3g::tpl::Node::Kind::Text);
  CHECK(parsed->at(2).text == "c");
}

TEST_CASE("parseTemplate trims whitespace inside braces") {
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
      s3g::tpl::parseTemplate("{{ title }}");

  REQUIRE(parsed.has_value());
  REQUIRE(parsed->size() == 1);

  CHECK(parsed->at(0).kind == s3g::tpl::Node::Kind::Value);
  CHECK(parsed->at(0).name == "title");
}

TEST_CASE("parseTemplate compiles slot nodes") {
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
      s3g::tpl::parseTemplate("{{slot alpha}}{{slot beta}}");

  REQUIRE(parsed.has_value());
  REQUIRE(parsed->size() == 2);

  CHECK(parsed->at(0).kind == s3g::tpl::Node::Kind::Slot);
  CHECK(parsed->at(0).name == "alpha");

  CHECK(parsed->at(1).kind == s3g::tpl::Node::Kind::Slot);
  CHECK(parsed->at(1).name == "beta");
}

TEST_CASE("parseTemplate trims whitespace in slot tags") {
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
      s3g::tpl::parseTemplate("{{ slot alpha }}");

  REQUIRE(parsed.has_value());
  REQUIRE(parsed->size() == 1);

  CHECK(parsed->at(0).kind == s3g::tpl::Node::Kind::Slot);
  CHECK(parsed->at(0).name == "alpha");
}

TEST_CASE("a token starting with slot is a value unless followed by space") {
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
      s3g::tpl::parseTemplate("{{slotfoo}}");

  REQUIRE(parsed.has_value());
  REQUIRE(parsed->size() == 1);

  CHECK(parsed->at(0).kind == s3g::tpl::Node::Kind::Value);
  CHECK(parsed->at(0).name == "slotfoo");
}

TEST_CASE("parseTemplate rejects malformed slot tags") {
  CHECK_FALSE(s3g::tpl::parseTemplate("{{slot}}"));
  CHECK_FALSE(s3g::tpl::parseTemplate("{{slot  }}"));
}

TEST_CASE("parseTemplate rejects unmatched block tags") {
  CHECK_FALSE(s3g::tpl::parseTemplate("{{#when key}}"));
  CHECK_FALSE(s3g::tpl::parseTemplate("{{/when}}"));
  CHECK_FALSE(s3g::tpl::parseTemplate("{{#when x}}{{#each y}}{{/when}}{{/each}}"));
  CHECK_FALSE(s3g::tpl::parseTemplate("{{#whenx}}"));
  CHECK_FALSE(s3g::tpl::parseTemplate("{{#when}}"));
  CHECK_FALSE(s3g::tpl::parseTemplate("{{/bogus}}"));
  CHECK_FALSE(s3g::tpl::parseTemplate("{{#each key}}"));
}

TEST_CASE("values render from the frame") {
  s3g::tpl::Frame frame = frameWith("main");
  frame.values["name"] = "Hello";

  const std::expected<std::string, s3g::BuildError> out =
      renderText("Hi {{name}}", frame, {});

  REQUIRE(out.has_value());

  CHECK(*out == "Hi Hello");
}

TEST_CASE("missing values render empty") {
  s3g::tpl::Frame frame = frameWith("main");
  frame.values["name"] = "Hello";

  const std::expected<std::string, s3g::BuildError> out =
      renderText("{{name}} {{missing}}", frame, {});

  REQUIRE(out.has_value());

  CHECK(*out == "Hello ");
}

TEST_CASE("values are inserted literally even when they contain {{") {
  s3g::tpl::Frame frame = frameWith("main");
  frame.values["v"] = "a{{b}}c";

  const std::expected<std::string, s3g::BuildError> out =
      renderText("{{v}}", frame, {});

  REQUIRE(out.has_value());

  CHECK(*out == "a{{b}}c");
}

TEST_CASE("when renders only for non-empty values") {
  s3g::tpl::Frame frame = frameWith("main");
  frame.values["flag"] = "yes";

  const std::expected<std::string, s3g::BuildError> first =
      renderText("{{#when flag}}on{{/when}}", frame, {});

  REQUIRE(first.has_value());

  CHECK(*first == "on");

  frame.values["flag"] = "";

  const std::expected<std::string, s3g::BuildError> second =
      renderText("{{#when flag}}on{{/when}}", frame, {});

  REQUIRE(second.has_value());

  CHECK(second->empty());

  frame.values.clear();
  const std::expected<std::string, s3g::BuildError> third =
      renderText("{{#when flag}}on{{/when}}", frame, {});

  REQUIRE(third.has_value());

  CHECK(third->empty());
}

TEST_CASE("when treats false and zero strings as falsy") {
  const char *falsyValues[] = {"", "false", "0"};

  for (const char *value : falsyValues) {
    CAPTURE(value);

    s3g::tpl::Frame frame = frameWith("main");
    frame.values["flag"] = value;

    const std::expected<std::string, s3g::BuildError> out =
        renderText("{{#when flag}}on{{/when}}", frame, {});

    REQUIRE(out.has_value());

    CHECK(out->empty());
  }

  const char *truthyValues[] = {"true", "1",  "False", "FALSE",
                                "no",   "00", "0 ",    " 0"};

  for (const char *value : truthyValues) {
    CAPTURE(value);

    s3g::tpl::Frame frame = frameWith("main");
    frame.values["flag"] = value;

    const std::expected<std::string, s3g::BuildError> out =
        renderText("{{#when flag}}on{{/when}}", frame, {});

    REQUIRE(out.has_value());

    CHECK(*out == "on");
  }
}

TEST_CASE("each iterates a list value") {
  s3g::tpl::Frame frame = frameWith("main");
  s3g::tpl::Frame first;
  first.values["name"] = "a";

  s3g::tpl::Frame second;
  second.values["name"] = "b";
  frame.lists["tags"].push_back(std::move(first));
  frame.lists["tags"].push_back(std::move(second));

  const std::expected<std::string, s3g::BuildError> out =
      renderText("{{#each tags}}<x>{{name}}</x>{{/each}}", frame, {});

  REQUIRE(out.has_value());

  CHECK(*out == "<x>a</x><x>b</x>");
}

TEST_CASE("missing each list renders nothing") {
  s3g::tpl::Frame frame = frameWith("main");

  const std::expected<std::string, s3g::BuildError> out =
      renderText("{{#each tags}}<x>{{name}}</x>{{/each}}", frame, {});

  REQUIRE(out.has_value());

  CHECK(out->empty());
}
TEST_CASE("each and when nest") {
  s3g::tpl::Frame frame = frameWith("main");
  s3g::tpl::Frame first;
  first.values["name"] = "a";
  first.values["on"] = "yes";

  s3g::tpl::Frame second;
  second.values["name"] = "b";
  frame.lists["tags"].push_back(std::move(first));
  frame.lists["tags"].push_back(std::move(second));

  const std::expected<std::string, s3g::BuildError> out = renderText(
      "{{#each tags}}{{#when on}}Y{{name}}{{/when}}{{/each}}", frame, {});

  REQUIRE(out.has_value());

  CHECK(*out == "Ya");
}
TEST_CASE("a filled slot renders child frames with their own snippets") {
  const std::expected<std::map<std::string, std::vector<s3g::tpl::Node>>,
                      s3g::BuildError>
      snippets =
          compile({{"outer", "A{{slot items}}B"}, {"inner", "[{{text}}]"}});

  REQUIRE(snippets.has_value());

  s3g::tpl::Frame inner;
  inner.snippet = "inner";
  inner.values["text"] = "hi";

  s3g::tpl::Frame outer;
  outer.snippet = "outer";
  outer.slots["items"].push_back(std::move(inner));

  const std::expected<std::string, s3g::BuildError> out =
      renderText("A{{slot items}}B", outer, *snippets);

  REQUIRE(out.has_value());

  CHECK(*out == "A[hi]B");
}

TEST_CASE("an unfilled slot renders nothing") {
  s3g::tpl::Frame outer = frameWith("outer");
  outer.values["label"] = "unused";

  const std::expected<std::string, s3g::BuildError> out =
      renderText("A{{slot nav}}B", outer, {});

  REQUIRE(out.has_value());

  CHECK(*out == "AB");
}

TEST_CASE("an empty slot list renders nothing") {
  s3g::tpl::Frame outer = frameWith("outer");
  outer.slots["nav"];

  const std::expected<std::string, s3g::BuildError> out =
      renderText("A{{slot nav}}B", outer, {});

  REQUIRE(out.has_value());

  CHECK(*out == "AB");
}

TEST_CASE("value lookup walks up the scope chain") {
  const std::expected<std::map<std::string, std::vector<s3g::tpl::Node>>,
                      s3g::BuildError>
      snippets = compile({{"outer", "{{site}}|{{slot items}}"},
                          {"inner", "{{site}}|{{name}}"}});

  REQUIRE(snippets.has_value());

  s3g::tpl::Frame inner;
  inner.snippet = "inner";
  inner.values["name"] = "N";

  s3g::tpl::Frame outer;
  outer.snippet = "outer";
  outer.values["site"] = "S";
  outer.slots["items"].push_back(std::move(inner));

  const std::expected<std::string, s3g::BuildError> out =
      renderText("{{site}}|{{slot items}}", outer, *snippets);

  REQUIRE(out.has_value());

  CHECK(*out == "S|S|N");
}

TEST_CASE("renderTemplate fails on unknown child snippet") {
  const std::expected<std::map<std::string, std::vector<s3g::tpl::Node>>,
                      s3g::BuildError>
      snippets = compile({{"outer", "{{slot items}}"}});

  REQUIRE(snippets.has_value());

  s3g::tpl::Frame child;
  child.snippet = "ghost";

  s3g::tpl::Frame outer;
  outer.snippet = "outer";
  outer.slots["items"].push_back(std::move(child));

  const std::expected<std::string, s3g::BuildError> result =
      renderText("{{slot items}}", outer, *snippets);

  CHECK_FALSE(result.has_value());
  CHECK(result.error().formatted().find("unknown snippet 'ghost'") !=
        std::string::npos);
}

TEST_CASE("parseTemplate records byte offsets for tag nodes") {
  const std::string source = "x{{ #when flag }}{{ deep }}{{ /when }}y";
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
      s3g::tpl::parseTemplate(source);

  REQUIRE(parsed.has_value());
  REQUIRE(parsed->size() == 3);

  CHECK(parsed->at(0).byteOffset == 0);
  CHECK(parsed->at(1).kind == s3g::tpl::Node::Kind::When);
  CHECK(parsed->at(1).byteOffset == source.find("{{ #when"));
  REQUIRE(parsed->at(1).children.size() == 1);
  CHECK(parsed->at(1).children.front().kind == s3g::tpl::Node::Kind::Value);
  CHECK(parsed->at(1).children.front().byteOffset == source.find("{{ deep"));

  const std::string slots = "{{slot alpha}}{{ #each list }}{{name}}{{ /each }}";
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsedSlots =
      s3g::tpl::parseTemplate(slots);

  REQUIRE(parsedSlots.has_value());
  REQUIRE(parsedSlots->size() == 2);

  CHECK(parsedSlots->at(0).kind == s3g::tpl::Node::Kind::Slot);
  CHECK(parsedSlots->at(0).name == "alpha");
  CHECK(parsedSlots->at(0).byteOffset == slots.find("{{slot"));
  CHECK(parsedSlots->at(1).kind == s3g::tpl::Node::Kind::Each);
  CHECK(parsedSlots->at(1).byteOffset == slots.find("{{ #each"));
  REQUIRE(parsedSlots->at(1).children.size() == 1);
  CHECK(parsedSlots->at(1).children.front().kind == s3g::tpl::Node::Kind::Value);
  CHECK(parsedSlots->at(1).children.front().byteOffset ==
        slots.find("{{name}}"));
}

TEST_CASE("parseTemplate error offset converts to line/col at the boundary") {
  const std::string source = "line1\n{{#when}}";
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
      s3g::tpl::parseTemplate(source);

  CHECK_FALSE(parsed.has_value());
  CHECK(parsed.error().message.find("requires a key") != std::string::npos);

  const auto [line, col] =
      s3g::tpl::offsetToLineCol(source, parsed.error().byteOffset);
  CHECK(line == 2);
  CHECK(col == 1);
}

TEST_CASE("parseTemplate rejects mismatched and unknown block tags") {
  const auto error = [](std::string_view source) {
    const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
        s3g::tpl::parseTemplate(source);
    return parsed ? std::string{} : parsed.error().message;
  };

  CHECK(error("{{#when flag}}{{/each}}") ==
        "mismatched closing tag '{{/each}}'");
  CHECK(error("{{/foo}}") == "unknown closing tag '{{/foo}}'");
  CHECK(error("{{#foo}}") == "unknown block tag '{{#foo}}'");
  CHECK(error("{{#when}}") == "{{#when}} requires a key");
  CHECK(error("{{#each}}") == "{{#each}} requires a key");
}

TEST_CASE("when renders its else branch when the value is missing or empty") {
  const std::expected<std::map<std::string, std::vector<s3g::tpl::Node>>,
                      s3g::BuildError>
      snippets = compile({{"page", "x"}});
  REQUIRE(snippets.has_value());

  s3g::tpl::Frame frame = frameWith("page");
  const std::string source =
      "{{#when summary}}<p>{{summary}}</p>{{else}}<p>No summary.</p>"
      "{{/when}}";
  const std::expected<std::string, s3g::BuildError> empty =
      renderText(source, frame, *snippets);
  REQUIRE(empty.has_value());
  CHECK(*empty == "<p>No summary.</p>");

  frame.values["summary"] = "A summary";
  const std::expected<std::string, s3g::BuildError> filled =
      renderText(source, frame, *snippets);
  REQUIRE(filled.has_value());
  CHECK(*filled == "<p>A summary</p>");
}

TEST_CASE("each renders its else branch when the list is missing or empty") {
  const std::expected<std::map<std::string, std::vector<s3g::tpl::Node>>,
                      s3g::BuildError>
      snippets = compile({{"page", "x"}});
  REQUIRE(snippets.has_value());

  s3g::tpl::Frame frame = frameWith("page");
  const std::string source =
      "{{#each posts}}<p>{{title}}</p>{{else}}<p>No posts.</p>{{/each}}";
  const std::expected<std::string, s3g::BuildError> empty =
      renderText(source, frame, *snippets);
  REQUIRE(empty.has_value());
  CHECK(*empty == "<p>No posts.</p>");

  s3g::tpl::Frame first;
  first.values["title"] = "One";
  frame.lists["posts"].push_back(first);
  const std::expected<std::string, s3g::BuildError> filled =
      renderText(source, frame, *snippets);
  REQUIRE(filled.has_value());
  CHECK(*filled == "<p>One</p>");
}

TEST_CASE("else branches are independent for nested blocks") {
  const std::expected<std::map<std::string, std::vector<s3g::tpl::Node>>,
                      s3g::BuildError>
      snippets = compile({{"page", "x"}});
  REQUIRE(snippets.has_value());

  s3g::tpl::Frame frame = frameWith("page");
  frame.values["outer"] = "yes";
  frame.values["inner"] = "";

  const std::expected<std::string, s3g::BuildError> result = renderText(
      "{{#when outer}}A{{#when inner}}B{{else}}C{{/when}}{{else}}D"
      "{{/when}}",
      frame, *snippets);
  REQUIRE(result.has_value());
  CHECK(*result == "AC");
}

TEST_CASE("parser records both when and else branches") {
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
      s3g::tpl::parseTemplate(
          "{{#when flag}}yes{{else}}no{{/when}}"
          "{{#each rows}}row{{else}}empty{{/each}}");
  REQUIRE(parsed.has_value());
  REQUIRE(parsed->size() == 2);
  CHECK(parsed->at(0).kind == s3g::tpl::Node::Kind::When);
  REQUIRE(parsed->at(0).children.size() == 1);
  REQUIRE(parsed->at(0).elseChildren.size() == 1);
  CHECK(parsed->at(0).children[0].text == "yes");
  CHECK(parsed->at(0).elseChildren[0].text == "no");
  CHECK(parsed->at(1).kind == s3g::tpl::Node::Kind::Each);
  REQUIRE(parsed->at(1).children.size() == 1);
  REQUIRE(parsed->at(1).elseChildren.size() == 1);
  CHECK(parsed->at(1).children[0].text == "row");
  CHECK(parsed->at(1).elseChildren[0].text == "empty");
}

TEST_CASE("soundness events visit the unselected else branch") {
  const std::expected<std::map<std::string, std::vector<s3g::tpl::Node>>,
                      s3g::BuildError>
      snippets = compile({{"page", "x"}});
  REQUIRE(snippets.has_value());

  const std::string source =
      "{{#when flag}}shown{{else}}{{hidden}}{{/when}}";
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
      s3g::tpl::parseTemplate(source);
  REQUIRE(parsed.has_value());

  s3g::tpl::Frame frame = frameWith("page");
  frame.values["flag"] = "yes";
  std::vector<s3g::tpl::ResolutionEvent> events;
  std::string out;
  REQUIRE(s3g::tpl::renderTemplate(*parsed, frame, *snippets, out, &events));
  CHECK(out == "shown");
  bool hiddenLookup = false;
  for (const s3g::tpl::ResolutionEvent &event : events) {
    if (event.name == "hidden") {
      hiddenLookup = true;
      CHECK_FALSE(event.resolved);
    }
  }
  CHECK(hiddenLookup);
}

TEST_CASE("parseTemplate rejects invalid else placement") {
  const auto error = [](std::string_view source) {
    const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
        s3g::tpl::parseTemplate(source);
    return parsed ? std::string{} : parsed.error().message;
  };

  CHECK(error("{{else}}") ==
        "{{else}} is only valid inside a when or each block");
  CHECK(error("{{#when flag}}a{{else}}b{{else}}c{{/when}}") ==
        "a block may contain at most one {{else}}");
  CHECK(error("{{#when flag}}a{{else if other}}b{{/when}}").find(
            "{{else if}} is not supported") != std::string::npos);
}

TEST_CASE("soundness events visit both each branches") {
  const std::expected<std::map<std::string, std::vector<s3g::tpl::Node>>,
                      s3g::BuildError>
      snippets = compile({{"page", "x"}});
  REQUIRE(snippets.has_value());

  const std::string source =
      "{{#each rows}}{{hiddenBody}}{{else}}{{hiddenElse}}{{/each}}";
  const std::expected<std::vector<s3g::tpl::Node>, s3g::BuildError> parsed =
      s3g::tpl::parseTemplate(source);
  REQUIRE(parsed.has_value());

  const auto hiddenLookups = [&](const s3g::tpl::Frame &frame,
                                 std::string &rendered) {
    std::vector<s3g::tpl::ResolutionEvent> events;
    std::string out;
    REQUIRE(s3g::tpl::renderTemplate(*parsed, frame, *snippets, out, &events));
    rendered = out;
    std::vector<std::string> names;
    for (const s3g::tpl::ResolutionEvent &event : events) {
      if (event.name.starts_with("hidden") && !event.resolved) {
        names.push_back(event.name);
      }
    }
    return names;
  };

  s3g::tpl::Frame withItem = frameWith("page");
  s3g::tpl::Frame item;
  item.values["hiddenBody"] = "shown";
  withItem.lists["rows"].push_back(item);
  std::string rendered;
  CHECK(hiddenLookups(withItem, rendered) ==
        std::vector<std::string>{"hiddenElse"});
  CHECK(rendered == "shown");

  s3g::tpl::Frame empty = frameWith("page");
  CHECK(hiddenLookups(empty, rendered) ==
        std::vector<std::string>{"hiddenElse", "hiddenBody"});
  CHECK(rendered.empty());
}
