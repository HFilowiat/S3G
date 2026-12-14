// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "app/serve.hpp"
#include "app/report.hpp"
#include "core/escape.hpp"
#include <httplib.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <print>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace s3g {
namespace {

constexpr std::string_view kReloadScript = R"JS(() => {
  let current = typeof window.__s3gBuildId === 'number'
    ? window.__s3gBuildId
    : null;
  let box = null;

  function ensureBox() {
    if (box !== null) {
      return box;
    }
    box = document.createElement('div');
    box.id = '__s3g_status';
    box.style.cssText = [
      'position:fixed',
      'right:1rem',
      'bottom:1rem',
      'z-index:2147483647',
      'max-width:46rem',
      'max-height:40vh',
      'overflow:auto',
      'padding:0.75rem 1rem',
      'border-radius:0.5rem',
      'font:12px/1.5 ui-monospace,SFMono-Regular,Menlo,Consolas,monospace',
      'white-space:pre-wrap',
      'box-shadow:0 8px 30px rgba(0,0,0,0.35)',
      'display:none'
    ].join(';');
    document.body.appendChild(box);
    return box;
  }

  function render(status) {
    const panel = ensureBox();
    const count = (status.errorCount || 0) + (status.warningCount || 0);
    if (count === 0 && !status.error) {
      panel.style.display = 'none';
      return;
    }
    panel.style.display = 'block';
    panel.style.background = (status.errorCount || status.blocked)
      ? '#7f1d1d'
      : '#78350f';
    panel.style.color = '#fff';

    const lines = [];
    if (status.error) {
      lines.push('build: ' + status.error);
    }
    for (const finding of status.findings || []) {
      lines.push(finding);
    }
    const heading = 'S3G: ' + (status.errorCount || 0) + ' error(s), ' +
      (status.warningCount || 0) + ' warning(s)' +
      (status.blocked ? ' (output not updated)' : '');
    panel.textContent = lines.length ? heading + '\n' + lines.join('\n') : heading;
  }

  async function tick() {
    try {
      const response = await fetch('/__s3g/status', {cache: 'no-store'});
      if (response.ok) {
        const status = await response.json();
        if (current !== null && status.buildId !== current) {
          location.reload();
          return;
        }
        current = status.buildId;
        render(status);
      }
    } catch (error) {
      // The dev server may be restarting; try again next tick.
    }
    setTimeout(tick, 800);
  }

  if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', tick);
  } else {
    tick();
  }
})();
)JS";

std::string lowerExtension(const std::filesystem::path &path) {
  std::string extension = path.extension().string();
  std::ranges::transform(extension, extension.begin(), [](char character) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
  });
  return extension;
}

std::string jsonString(std::string_view value) {
  return "\"" + detail::jsonEscape(value) + "\"";
}

std::vector<std::string> formatFindings(const ServeBuildReport &report) {
  std::vector<std::string> findings;
  findings.reserve(report.audit.metadataWarnings.size() +
                   report.audit.orphanProse.size() +
                   report.audit.brokenLinks.size() +
                   report.audit.soundnessWarnings.size() +
                   report.audit.outputErrors.size() +
                   (report.previousWarning.empty() ? 0 : 1));
  for (const MetadataWarning &warning : report.audit.metadataWarnings) {
    std::string text =
        std::string{warning.severity == Severity::Error ? "error" : "warning"} +
        ": " + warning.page + ": " + warning.message;
    if (!warning.hint.empty()) {
      text += " (" + warning.hint + ")";
    }
    findings.push_back(std::move(text));
  }
  for (const std::string &orphan : report.audit.orphanProse) {
    findings.push_back("warning: prose file is never referenced: " + orphan +
                       " (reference it from config or delete it)");
  }
  for (const LinkCheckResult &link : report.audit.brokenLinks) {
    std::string text = "error: " + link.sourcePage + ": broken link -> " +
                       link.linkTarget;
    if (!link.hint.empty()) {
      text += " (" + link.hint + ")";
    }
    findings.push_back(std::move(text));
  }
  for (const SoundnessWarning &warning : report.audit.soundnessWarnings) {
    findings.push_back(
        std::string{warning.severity == Severity::Error ? "error" : "warning"} +
        ": " + formatSoundness(warning));
  }
  for (const std::string &error : report.audit.outputErrors) {
    findings.push_back("error: " + error);
  }
  if (!report.previousWarning.empty()) {
    findings.push_back("warning: " + report.previousWarning);
  }
  return findings;
}

ServeStatus makeStatus(const ServeBuildReport &report, size_t buildId) {
  ServeStatus status;
  status.buildId = buildId;
  status.wroteOutput = report.wroteOutput;
  status.blocked = !report.wroteOutput && report.error.empty();
  status.errorCount = report.audit.errorCount() + (report.error.empty() ? 0 : 1);
  status.warningCount =
      report.audit.warningCount() + (report.previousWarning.empty() ? 0 : 1);
  status.pageCount = report.pageCount;
  status.pageKindSummary = report.pageKindSummary;
  status.error = report.error;
  status.findings = formatFindings(report);
  return status;
}

class StatusState {
public:
  void update(const ServeStatus &status) {
    std::lock_guard lock(mutex_);
    status_ = status;
  }

  [[nodiscard]] ServeStatus snapshot() const {
    std::lock_guard lock(mutex_);
    return status_;
  }

private:
  mutable std::mutex mutex_;
  ServeStatus status_;
};

void printReport(const ServeBuildReport &report, bool doctor, bool quiet) {
  if (!report.error.empty()) {
    std::println(stderr, "{}", report.error);
    return;
  }

  if (doctor) {
    std::println("s3g serve, site status report");
    std::println("  {} pages", report.pageCount);
    if (!report.pageKindSummary.empty()) {
      std::println("  pages by kind: {}", report.pageKindSummary);
    }
    printAuditFindings(report.audit);
    if (!report.previousWarning.empty()) {
      std::println(stderr, "    warning: {}", report.previousWarning);
    }
    const size_t warningCount =
        report.audit.warningCount() + (report.previousWarning.empty() ? 0 : 1);
    std::println("{} error(s), {} warning(s)", report.audit.errorCount(),
                 warningCount);
    return;
  }

  printGenerateFindings(report.audit, report.previousWarning);
  const size_t warningCount =
      report.audit.warningCount() + (report.previousWarning.empty() ? 0 : 1);
  if (report.audit.hasErrors() || warningCount > 0) {
    std::println(stderr, "{} error(s), {} warning(s)",
                 report.audit.errorCount(), warningCount);
  }
  if (!quiet && report.wroteOutput) {
    std::println("built {} pages", report.pageCount);
  }
}

void addStamps(const std::filesystem::path &directory,
               std::map<std::string, std::filesystem::file_time_type> &stamps) {
  std::error_code ec;
  if (!std::filesystem::is_directory(directory, ec) || ec) {
    return;
  }
  std::filesystem::recursive_directory_iterator iterator(
      directory, std::filesystem::directory_options::skip_permission_denied,
      ec);
  const std::filesystem::recursive_directory_iterator end;
  if (ec) {
    return;
  }
  for (; iterator != end; iterator.increment(ec)) {
    if (ec) {
      ec.clear();
      continue;
    }
    std::error_code fileEc;
    if (!iterator->is_regular_file(fileEc) || fileEc) {
      continue;
    }
    const auto modified = std::filesystem::last_write_time(iterator->path(),
                                                           fileEc);
    if (!fileEc) {
      stamps.emplace(iterator->path().lexically_normal().generic_string(),
                     modified);
    }
  }
}

std::map<std::string, std::filesystem::file_time_type>
collectStamps(const CliOptions &options) {
  std::map<std::string, std::filesystem::file_time_type> stamps;
  std::error_code ec;
  if (std::filesystem::is_regular_file(options.input, ec) && !ec) {
    const auto modified = std::filesystem::last_write_time(options.input, ec);
    if (!ec) {
      stamps.emplace(options.input.lexically_normal().generic_string(),
                     modified);
    }
  }
  addStamps(options.templates, stamps);
  addStamps(options.proseDir, stamps);
  addStamps(options.staticDir, stamps);
  return stamps;
}

} // namespace

std::optional<std::filesystem::path>
resolveServePath(const std::filesystem::path &outputRoot,
                 std::string_view urlPath) {
  if (urlPath.find('\0') != std::string_view::npos) {
    return std::nullopt;
  }

  std::string relative{urlPath};
  if (const size_t first = relative.find_first_not_of('/');
      first != std::string::npos) {
    relative.erase(0, first);
  } else {
    relative.clear();
  }
  if (relative.empty()) {
    relative = "index.html";
  } else if (relative.back() == '/') {
    relative += "index.html";
  }

  const std::filesystem::path relativePath{relative};
  if (relativePath.is_absolute()) {
    return std::nullopt;
  }
  for (const std::filesystem::path &part : relativePath) {
    if (part == "..") {
      return std::nullopt;
    }
  }

  std::error_code ec;
  const std::filesystem::path root =
      std::filesystem::weakly_canonical(outputRoot, ec);
  if (ec) {
    return std::nullopt;
  }
  std::filesystem::path candidate =
      std::filesystem::weakly_canonical(root / relativePath, ec);
  if (ec) {
    return std::nullopt;
  }
  if (std::filesystem::is_directory(candidate, ec) && !ec) {
    candidate = std::filesystem::weakly_canonical(candidate / "index.html", ec);
  }
  if (ec) {
    return std::nullopt;
  }

  const std::string rootText = root.generic_string();
  const std::string candidateText = candidate.generic_string();
  const std::string rootPrefix = rootText == "/" ? "/" : rootText + "/";
  if (candidateText != rootText && !candidateText.starts_with(rootPrefix)) {
    return std::nullopt;
  }
  if (!std::filesystem::is_regular_file(candidate, ec) || ec) {
    return std::nullopt;
  }
  return candidate;
}

std::string injectReloadScript(std::string html, size_t buildId) {
  const std::string tag =
      "<script>window.__s3gBuildId = " + std::to_string(buildId) +
      ";</script>\n<script src=\"/__s3g/reload.js\"></script>\n";
  size_t body = html.rfind("</body>");
  if (body == std::string::npos) {
    body = html.rfind("</BODY>");
  }
  if (body != std::string::npos) {
    html.insert(body, tag);
    return html;
  }
  html.append(tag);
  return html;
}

std::string formatServeStatusJson(const ServeStatus &status) {
  std::string out{"{\n"};
  out += "  \"buildId\": " + std::to_string(status.buildId) + ",\n";
  out += "  \"wroteOutput\": " +
         std::string{status.wroteOutput ? "true" : "false"} + ",\n";
  out += "  \"blocked\": " + std::string{status.blocked ? "true" : "false"} +
         ",\n";
  out += "  \"errorCount\": " + std::to_string(status.errorCount) + ",\n";
  out += "  \"warningCount\": " + std::to_string(status.warningCount) + ",\n";
  out += "  \"pageCount\": " + std::to_string(status.pageCount) + ",\n";
  out += "  \"pageKindSummary\": " + jsonString(status.pageKindSummary) + ",\n";
  out += "  \"error\": " + jsonString(status.error) + ",\n";
  out += "  \"findings\": [";
  for (size_t index = 0; index < status.findings.size(); ++index) {
    if (index > 0) {
      out += ", ";
    }
    out += jsonString(status.findings[index]);
  }
  out += "]\n}\n";
  return out;
}

int runServe(const CliOptions &options, const ServeBuildCallback &build) {
  std::mutex outputMutex;
  StatusState status;
  size_t buildId = 0;

  ServeBuildReport initial = build();
  if (initial.wroteOutput) {
    ++buildId;
  }
  status.update(makeStatus(initial, buildId));
  printReport(initial, options.doctor, options.quiet);

  std::error_code ec;
  if (!std::filesystem::is_directory(options.output, ec) || ec) {
    std::println(stderr,
                 "serve: no output directory to serve; fix the build first");
    return EXIT_FAILURE;
  }

  httplib::Server server;

  server.Get("/__s3g/build-id", [&status](const httplib::Request &,
                                          httplib::Response &response) {
    const ServeStatus snapshot = status.snapshot();
    response.set_header("Cache-Control", "no-store");
    response.set_content(std::to_string(snapshot.buildId),
                         "text/plain; charset=utf-8");
  });

  server.Get("/__s3g/status", [&status](const httplib::Request &,
                                        httplib::Response &response) {
    const ServeStatus snapshot = status.snapshot();
    response.set_header("Cache-Control", "no-store");
    response.set_content(formatServeStatusJson(snapshot),
                         "application/json; charset=utf-8");
  });

  server.Get("/__s3g/reload.js", [](const httplib::Request &,
                                    httplib::Response &response) {
    response.set_header("Cache-Control", "no-store");
    response.set_content(std::string{kReloadScript},
                         "text/javascript; charset=utf-8");
  });

  server.Get(R"(/.*)", [&options, &outputMutex, &status](
                           const httplib::Request &request,
                           httplib::Response &response) {
    std::lock_guard lock(outputMutex);
    const std::optional<std::filesystem::path> resolved =
        resolveServePath(options.output, request.path);
    if (!resolved) {
      response.status = 404;
      response.set_content("Not found\n", "text/plain; charset=utf-8");
      return;
    }

    response.set_header("Cache-Control", "no-store");
    const std::string extension = lowerExtension(*resolved);
    if (extension == ".html" || extension == ".htm") {
      std::ifstream stream(*resolved, std::ios::binary);
      if (!stream) {
        response.status = 500;
        response.set_content("Can't read page\n", "text/plain; charset=utf-8");
        return;
      }
      std::string html{std::istreambuf_iterator<char>(stream),
                       std::istreambuf_iterator<char>()};
      const ServeStatus snapshot = status.snapshot();
      response.set_content(injectReloadScript(std::move(html),
                                              snapshot.buildId),
                           "text/html; charset=utf-8");
      return;
    }

    response.set_file_content(resolved->string());
  });

  std::atomic<bool> stop{false};
  std::thread watcher([&options, &outputMutex, &status, &build, &buildId,
                       &stop] {
    auto stamps = collectStamps(options);
    while (!stop.load()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(400));
      if (stop.load()) {
        break;
      }

      auto next = collectStamps(options);
      if (next == stamps) {
        continue;
      }
      stamps = std::move(next);

      std::this_thread::sleep_for(std::chrono::milliseconds(150));
      auto stable = collectStamps(options);
      if (stable != stamps) {
        stamps = std::move(stable);
        continue;
      }

      ServeBuildReport report;
      {
        std::lock_guard lock(outputMutex);
        report = build();
        if (report.wroteOutput) {
          ++buildId;
        }
        status.update(makeStatus(report, buildId));
      }
      printReport(report, options.doctor, options.quiet);
    }
  });

  std::println("s3g serve: http://{}:{}", options.host, options.port);
  if (!options.quiet) {
    std::println("watching config, templates, prose and static");
  }
  const bool listening = server.listen(options.host, options.port);
  stop.store(true);
  if (watcher.joinable()) {
    watcher.join();
  }
  if (!listening) {
    std::println(stderr, "serve: failed to listen on {}:{}", options.host,
                 options.port);
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}

} // namespace s3g
