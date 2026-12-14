// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "audit/checker.hpp"
#include "app/cli.hpp"
#include "app/init.hpp"
#include "app/inspect.hpp"
#include "app/serve.hpp"
#include "config/graph.hpp"
#include "output/feed.hpp"
#include "core/filesystem.hpp"
#include "output/manifest.hpp"
#include "output/plan.hpp"
#include "prose/prose.hpp"
#include "render/renderer.hpp"
#include "app/report.hpp"
#include "render/scanner.hpp"
#include "output/static.hpp"
#include "config/yaml.hpp"
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace s3g {
namespace {

std::expected<void, BuildError> requirePath(const std::string &role,
                                            const std::filesystem::path &path,
                                            bool quiet) {
  if (!quiet) {
    std::println("checking for {}...", path.string());
  }
  const std::expected<bool, BuildError> found =
      pathExists(path.string());
  if (!found) {
    return std::unexpected(
        wrapError(found, "can't access " + role + " '" + path.string() + "'"));
  }
  if (!*found) {
    return std::unexpected(
        BuildError{role + " '" + path.string() + "' not found"});
  }
  if (!quiet) {
    std::println("{} found", path.string());
  }
  return {};
}

int fail(const BuildError &error) {
  std::println(stderr, "{}", error.formattedWithLocation());
  return EXIT_FAILURE;
}

struct LoadedInput {
  ScanResult htmlFiles;
  std::unique_ptr<SiteConfig> site;
  SiteGraph graph;
};

std::expected<LoadedInput, BuildError>
loadInput(const CliOptions &options, bool requireTemplates = true) {
  ScanResult htmlTemplates;
  if (requireTemplates) {
    const std::expected<void, BuildError> templatesOk =
        requirePath("templates directory", options.templates, options.quiet);
    if (!templatesOk) {
      return std::unexpected(templatesOk.error());
    }
    const std::expected<ScanResult, BuildError> scanned =
        findHtmlFiles(options.templates);
    if (!scanned) {
      return std::unexpected(scanned.error());
    }
    htmlTemplates = *scanned;

    if (!options.quiet) {
      for (const std::filesystem::path &truncated :
           htmlTemplates.truncatedDirectories) {
        std::println(stderr,
                     "warning: template scan stopped at depth {}, skipping {}",
                     kMaxScanDepth, truncated.string());
      }
      std::println("found {} .html files", htmlTemplates.htmlFiles.size());
    }

    if (htmlTemplates.htmlFiles.empty()) {
      return std::unexpected(BuildError{"no HTML templates found in " +
                                        options.templates.string()});
    }
  }

  const std::expected<void, BuildError> inputOk =
      requirePath("site config", options.input, options.quiet);
  if (!inputOk) {
    return std::unexpected(inputOk.error());
  }

  std::expected<ParsedSite, BuildError> parsed =
      parseConfigWithGraph(options.input.string(), options.drafts);
  if (!parsed) {
    return std::unexpected(BuildError{options.input.string() + ": " +
                                      parsed.error().formattedWithLocation()});
  }
  if (!options.quiet) {
    std::println("parsed {} pages from {} collection(s)",
                 parsed->site->pages.size(),
                 parsed->site->collections.size());
  }

  return LoadedInput{std::move(htmlTemplates), std::move(parsed->site),
                     std::move(parsed->graph)};
}

std::expected<SnippetSet, BuildError> loadSnippetSet(const LoadedInput &input,
                                                     bool quiet) {
  const std::expected<SnippetSet, BuildError> snippets =
      loadSnippets(input.htmlFiles.htmlFiles);
  if (!snippets) {
    return std::unexpected(snippets.error());
  }
  if (!quiet) {
    std::println("compiled {} snippets", snippets->nodes.size());
  }
  return snippets;
}

int runDoctorCmd(const CliOptions &options, const LoadedInput &input) {
  const std::expected<SnippetSet, BuildError> snippets =
      loadSnippetSet(input, options.quiet);
  if (!snippets) {
    return fail(snippets.error());
  }

  const std::expected<std::vector<std::string>, BuildError> staticPaths =
      listStaticFiles(options.staticDir);
  if (!staticPaths) {
    return fail(staticPaths.error());
  }

  const SiteConfig &site = *input.site;
  const std::expected<AuditReport, BuildError> report =
      runDoctor(site, *snippets, options.proseDir, input.graph, *staticPaths,
                options.staticDir);
  if (!report) {
    return fail(report.error());
  }

  if (!options.quiet) {
    std::println("s3g doctor, site status report");
    std::println("  {} pages rendered", site.pages.size());
    std::println("  pages by kind: {}", formatPageKindCounts(input.graph));

    const auto section = [](size_t count, std::string_view label) {
      if (count > 0) {
        std::println("");
        std::println("  {} {}", count, label);
      }
    };
    section(report->errorCount(), "error(s)");
    section(report->warningCount(), "warning(s)");
  }

  printAuditFindings(*report);

  std::println("");
  std::println("{} error(s), {} warning(s)", report->errorCount(),
               report->warningCount());

  if (report->hasErrors() ||
      (options.strict && report->hasWarnings())) {
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}

int runInitCmd(const CliOptions &options) {
  const std::expected<std::vector<std::filesystem::path>, BuildError> files =
      createStarterSite(options.initDir, options.force);
  if (!files) {
    return fail(files.error());
  }

  std::println("created {}", options.initDir.string());
  for (const std::filesystem::path &file : *files) {
    std::println("  {}", file.string());
  }
  std::println("");
  std::println("next:");
  std::println("  cd {}", options.initDir.string());
  std::println("  s3g");
  return EXIT_SUCCESS;
}

int runGraphCmd(const LoadedInput &input) {
  std::print("{}", formatGraphJson(*input.site, input.graph));
  return EXIT_SUCCESS;
}

int runExplainCmd(const LoadedInput &input, std::string_view pagePath) {
  const std::expected<std::string, BuildError> explanation =
      formatExplain(input.graph, pagePath);
  if (!explanation) {
    return fail(explanation.error());
  }
  std::print("{}", *explanation);
  return EXIT_SUCCESS;
}

// Machine-readable outputs generated before the write phase.
struct GeneratedWebOutputs {
  const FeedConfig *feed = nullptr;
  const SitemapConfig *sitemap = nullptr;
  std::optional<std::string> feedXml;
  std::optional<std::string> sitemapXml;
};

// graph supplies feed and sitemap order.
std::expected<GeneratedWebOutputs, BuildError>
generateWebOutputs(const SiteConfig &site, const SiteGraph &graph) {
  GeneratedWebOutputs outputs;
  if (site.feed) {
    outputs.feed = &*site.feed;
    std::expected<std::string, BuildError> generated =
        generateAtomFeed(site, graph);
    if (!generated) {
      return std::unexpected(
          wrapError(generated, "failed to generate feed").error());
    }
    outputs.feedXml = std::move(*generated);
  }
  if (site.sitemap) {
    outputs.sitemap = &*site.sitemap;
    std::expected<std::string, BuildError> generated =
        generateSitemap(site, graph);
    if (!generated) {
      return std::unexpected(
          wrapError(generated, "failed to generate sitemap").error());
    }
    outputs.sitemapXml = std::move(*generated);
  }
  return outputs;
}

std::expected<void, BuildError>
writeBuildOutputs(const CliOptions &options, const RenderResult &rendered,
                  const GeneratedWebOutputs &outputs, const OutputPlan &plan,
                  const std::optional<Manifest> &previous) {
  const std::expected<void, BuildError> generated =
      writeRenderedPages(rendered.pages, options.output);
  if (!generated) {
    return generated;
  }
  if (outputs.feedXml) {
    const std::expected<void, BuildError> written = writeFileAtomic(
        options.output / outputs.feed->path, *outputs.feedXml);
    if (!written) {
      return written;
    }
  }
  if (outputs.sitemapXml) {
    const std::expected<void, BuildError> written = writeFileAtomic(
        options.output / outputs.sitemap->path, *outputs.sitemapXml);
    if (!written) {
      return written;
    }
  }

  const std::expected<std::vector<std::string>, BuildError> copied =
      copyStatic(options.staticDir, options.output, plan.staticPaths);
  if (!copied) {
    return std::unexpected(copied.error());
  }

  const std::expected<void, BuildError> manifest =
      writeManifest(options.output, plan.manifest);
  if (!manifest) {
    return manifest;
  }
  if (previous) {
    return removeStaleOutputs(options.output, *previous, plan.manifest);
  }
  return {};
}

// previousWarning is a manifest read warning, empty when none.
bool hasStrictWarnings(const AuditReport &audit,
                         std::string_view previousWarning) {
  return audit.hasWarnings() || !previousWarning.empty();
}

struct BuildOutcome {
  AuditReport audit;
  std::string previousWarning;
  bool wroteOutput{false};
  size_t staticCount{0};
};

std::expected<BuildOutcome, BuildError>
buildSite(const CliOptions &options, const LoadedInput &input) {
  if (options.clean) {
    std::error_code ec;
    std::filesystem::remove_all(options.output, ec);
    if (ec) {
      return std::unexpected(BuildError{"can't clean output directory '" +
                                        options.output.string() + "': " +
                                        ec.message()});
    }
  }

  const std::expected<SnippetSet, BuildError> snippets =
      loadSnippetSet(input, options.quiet);
  if (!snippets) {
    return std::unexpected(snippets.error());
  }

  const SiteConfig &site = *input.site;
  prose::Cache proseCache;
  const std::expected<SiteFrames, BuildError> frames =
      buildSiteFrames(site, options.proseDir, input.graph, proseCache,
                      *snippets);
  if (!frames) {
    return std::unexpected(wrapError(frames, "render failed").error());
  }

  const std::expected<std::vector<std::string>, BuildError> staticPaths =
      listStaticFiles(options.staticDir);
  if (!staticPaths) {
    return std::unexpected(staticPaths.error());
  }

  const RenderedLinkContext linkContext =
      makeRenderedLinkContext(site, input.graph, *staticPaths);
  std::vector<LinkCheckResult> renderedLinks;
  const RenderedPageVisitor visitor =
      [&linkContext, &renderedLinks](const RenderedPage &page) {
        checkRenderedPageLinks(page, linkContext, renderedLinks);
      };

  const std::expected<RenderResult, BuildError> rendered =
      renderSite(site, *snippets, *frames, true, visitor);
  if (!rendered) {
    return std::unexpected(wrapError(rendered, "render failed").error());
  }

  BuildOutcome outcome;
  outcome.audit =
      runAudit(site, *snippets, options.proseDir, rendered->events,
               input.graph, proseCache, *staticPaths, renderedLinks,
               options.staticDir);

  std::optional<Manifest> previous;
  if (!options.clean) {
    const std::expected<Manifest, BuildError> read =
        readManifest(options.output);
    if (!read) {
      outcome.previousWarning = read.error().formatted();
    } else {
      previous = *read;
    }
  }

  if (outcome.audit.hasErrors() ||
      (options.strict &&
       hasStrictWarnings(outcome.audit, outcome.previousWarning))) {
    return outcome;
  }

  const std::expected<OutputPlan, BuildError> plan =
      planOutputs(site, *rendered, *staticPaths);
  if (!plan) {
    return std::unexpected(plan.error());
  }

  const std::expected<GeneratedWebOutputs, BuildError> webOutputs =
      generateWebOutputs(site, input.graph);
  if (!webOutputs) {
    return std::unexpected(webOutputs.error());
  }

  const std::expected<void, BuildError> written =
      writeBuildOutputs(options, *rendered, *webOutputs, *plan, previous);
  if (!written) {
    return std::unexpected(written.error());
  }

  outcome.wroteOutput = true;
  outcome.staticCount = plan->staticPaths.size();
  return outcome;
}

int runGenerate(const CliOptions &options, const LoadedInput &input) {
  const std::expected<BuildOutcome, BuildError> outcome =
      buildSite(options, input);
  if (!outcome) {
    return fail(outcome.error());
  }

  printGenerateFindings(outcome->audit, outcome->previousWarning);

  const size_t warningCount =
      outcome->audit.warningCount() +
      (outcome->previousWarning.empty() ? 0 : 1);
  if (outcome->audit.hasErrors() || warningCount > 0) {
    std::println(stderr, "{} error(s), {} warning(s)",
                 outcome->audit.errorCount(), warningCount);
  }
  if (!outcome->wroteOutput) {
    return EXIT_FAILURE;
  }

  if (!options.quiet) {
    std::println("rendered {} pages", input.site->pages.size());
    std::println("pages by kind: {}", formatPageKindCounts(input.graph));
    if (input.site->feed) {
      std::println("generated {}", input.site->feed->path);
    }
    if (input.site->sitemap) {
      std::println("generated {}", input.site->sitemap->path);
    }
    if (outcome->staticCount > 0) {
      std::println("copied {} static file(s)", outcome->staticCount);
    }
  }

  return EXIT_SUCCESS;
}

int runServeCmd(const CliOptions &options) {
  CliOptions buildOptions = options;
  buildOptions.quiet = true;
  bool firstBuild = true;

  const ServeBuildCallback build = [&]() -> ServeBuildReport {
    CliOptions current = buildOptions;
    if (!firstBuild) {
      current.clean = false;
    }
    firstBuild = false;

    ServeBuildReport report;
    const std::expected<LoadedInput, BuildError> loaded =
        loadInput(current, true);
    if (!loaded) {
      report.error = loaded.error().formattedWithLocation();
      return report;
    }

    report.pageCount = loaded->site->pages.size();
    report.pageKindSummary = formatPageKindCounts(loaded->graph);

    const std::expected<BuildOutcome, BuildError> outcome =
        buildSite(current, *loaded);
    if (!outcome) {
      report.error = outcome.error().formattedWithLocation();
      return report;
    }

    report.audit = outcome->audit;
    report.previousWarning = outcome->previousWarning;
    report.wroteOutput = outcome->wroteOutput;
    return report;
  };

  return runServe(options, build);
}

} // namespace
} // namespace s3g

int main(int argc, char *argv[]) {

  const std::expected<s3g::CliOptions, int> parsedArgs =
      s3g::parseArgs(argc, argv);
  if (!parsedArgs) {
    return parsedArgs.error();
  }
  const s3g::CliOptions &options = *parsedArgs;
  if (options.init) {
    if (options.serve) {
      std::println(stderr, "init cannot be combined with --serve");
      return EXIT_FAILURE;
    }
    return s3g::runInitCmd(options);
  }
  if (options.serve) {
    return s3g::runServeCmd(options);
  }

  const bool inspect = options.graph || !options.explain.empty();
  s3g::CliOptions effective = options;
  if (inspect) {
    effective.quiet = true;
  }

  const std::expected<s3g::LoadedInput, s3g::BuildError> loaded =
      s3g::loadInput(effective, !inspect);
  if (!loaded) {
    return s3g::fail(loaded.error());
  }
  const s3g::LoadedInput &input = *loaded;

  if (effective.graph) {
    return s3g::runGraphCmd(input);
  }
  if (!effective.explain.empty()) {
    return s3g::runExplainCmd(input, effective.explain);
  }
  if (options.doctor) {
    return s3g::runDoctorCmd(options, input);
  }
  return s3g::runGenerate(options, input);
}
