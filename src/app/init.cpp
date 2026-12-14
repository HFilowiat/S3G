// SPDX-License-Identifier: MIT
// Copyright (C) 2026 Fifrok
#include "app/init.hpp"
#include "core/filesystem.hpp"
#include <array>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace s3g {
namespace {

struct StarterFile {
  std::string_view path;
  std::string_view content;
};

constexpr std::string_view kConfig = R"YAML(title: My Site
url: https://example.com
author: Your Name
description: A small site built with S3G.
language: en

sitemap:
  path: sitemap.xml

nav:
  - text: Home
    href: index.html
  - text: About
    href: about.html

pages:
  - path: index.html
    title: Home
    date: 2026-01-01
    description: Welcome to your new S3G site.
    elements:
      - snippet: hero
        title: My Site
        subtitle: A small site built with S3G.
        linkHref: about.html
        linkText: Learn more
      - snippet: proseContent
        from: index.md

  - path: about.html
    title: About
    date: 2026-01-01
    description: About this site.
    elements:
      - snippet: heading
        text: About
      - snippet: proseContent
        from: about.md
)YAML";

constexpr std::string_view kPage = R"HTML(<!doctype html>
<html lang="{{language}}">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>{{title}} · {{siteName}}</title>
  <meta name="description" content="{{description}}">
  <link rel="canonical" href="{{canonicalUrl}}">
  <link rel="stylesheet" href="{{rootPrefix}}style.css">
</head>
<body>
  <header class="site-header">
    <a class="brand" href="{{rootPrefix}}index.html">{{siteName}}</a>
    <nav>
      {{#each nav}}<a href="{{url}}">{{text}}</a>{{/each}}
    </nav>
  </header>

  <main>{{slot body}}</main>

  <footer class="site-footer">
    <p>{{siteName}} · {{author}}</p>
  </footer>
</body>
</html>
)HTML";

constexpr std::string_view kHero = R"HTML(<section class="hero">
  <h1>{{title}}</h1>
  <p class="subtitle">{{subtitle}}</p>
  <a class="button" href="{{linkHref}}">{{linkText}}</a>
</section>
)HTML";

constexpr std::string_view kHeading = R"HTML(<h2>{{text}}</h2>
)HTML";

constexpr std::string_view kProseContent =
    R"HTML(<article class="prose">{{prose}}</article>
)HTML";

constexpr std::string_view kIndexProse = R"MD(# Welcome

This site was created with `s3g init`.

Edit `config.yaml`, `templates/`, and `prose/` to make it yours.

- Add pages under `pages:`
- Add snippets under `templates/`
- Add shared styles under `static/style.css`
)MD";

constexpr std::string_view kAboutProse = R"MD(# About

This is the About page.

Replace this text with information about you or your project.
)MD";

constexpr std::string_view kStyle = R"CSS(:root {
  color-scheme: light dark;
  --background: #f8f7f4;
  --foreground: #1f2328;
  --muted: #5c6670;
  --accent: #0b6bcb;
  --border: #d9d7d1;
  --panel: #ffffff;
}

@media (prefers-color-scheme: dark) {
  :root {
    --background: #15171a;
    --foreground: #e8e6e1;
    --muted: #9aa4ae;
    --accent: #6cb6ff;
    --border: #30353b;
    --panel: #1d2024;
  }
}

* {
  box-sizing: border-box;
}

body {
  margin: 0;
  background: var(--background);
  color: var(--foreground);
  font-family: ui-sans-serif, system-ui, -apple-system, "Segoe UI", sans-serif;
  line-height: 1.65;
}

a {
  color: var(--accent);
}

.site-header,
.site-footer {
  max-width: 68rem;
  margin: 0 auto;
  padding: 1rem 1.5rem;
}

.site-header {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  justify-content: space-between;
  gap: 1rem;
  border-bottom: 1px solid var(--border);
}

.brand {
  color: var(--foreground);
  font-weight: 700;
  text-decoration: none;
}

.site-header nav {
  display: flex;
  flex-wrap: wrap;
  gap: 1rem;
}

.site-header nav a {
  text-decoration: none;
}

main {
  max-width: 68rem;
  margin: 0 auto;
  padding: 3rem 1.5rem;
}

.hero {
  padding: 4rem 2rem;
  border: 1px solid var(--border);
  border-radius: 1.25rem;
  background: var(--panel);
}

.hero h1 {
  margin: 0 0 0.5rem;
  font-size: clamp(2.25rem, 8vw, 4.5rem);
  line-height: 1.05;
}

.subtitle {
  margin: 0 0 2rem;
  color: var(--muted);
  font-size: 1.2rem;
}

.button {
  display: inline-block;
  padding: 0.7rem 1.1rem;
  border-radius: 0.6rem;
  background: var(--accent);
  color: var(--panel);
  font-weight: 600;
  text-decoration: none;
}

.prose {
  max-width: 46rem;
}

.prose h1,
.prose h2,
.prose h3 {
  line-height: 1.2;
}

.prose code {
  padding: 0.15rem 0.35rem;
  border-radius: 0.3rem;
  background: var(--panel);
  border: 1px solid var(--border);
  font-size: 0.9em;
}

.prose pre {
  overflow-x: auto;
  padding: 1rem;
  border: 1px solid var(--border);
  border-radius: 0.6rem;
  background: var(--panel);
}

.prose pre code {
  padding: 0;
  border: 0;
  background: transparent;
}

.site-footer {
  margin-top: 4rem;
  border-top: 1px solid var(--border);
  color: var(--muted);
}
)CSS";

constexpr std::string_view kReadme = R"MD(# My Site

Build the site:

```bash
s3g
```

Audit it:

```bash
s3g --doctor
```

The generated site is written to `site/`.
Preview it with any static file server, for example:

```bash
python3 -m http.server -d site 8080
```
)MD";

constexpr std::string_view kGitignore = "site/\n";

constexpr std::array<StarterFile, 10> kStarterFiles{{
    {"config.yaml", kConfig},
    {"README.md", kReadme},
    {".gitignore", kGitignore},
    {"templates/page.html", kPage},
    {"templates/hero.html", kHero},
    {"templates/heading.html", kHeading},
    {"templates/proseContent.html", kProseContent},
    {"prose/index.md", kIndexProse},
    {"prose/about.md", kAboutProse},
    {"static/style.css", kStyle},
}};

} // namespace

std::expected<std::vector<std::filesystem::path>, BuildError>
createStarterSite(const std::filesystem::path &directory, bool force) {
  if (directory.empty()) {
    return std::unexpected(BuildError{"destination directory must not be empty"});
  }

  std::error_code ec;
  if (std::filesystem::exists(directory, ec)) {
    if (ec) {
      return std::unexpected(
          BuildError{"can't inspect '" + directory.string() + "': " +
                     ec.message()});
    }
    if (!std::filesystem::is_directory(directory, ec) || ec) {
      return std::unexpected(BuildError{"'" + directory.string() +
                                        "' is not a directory"});
    }
  }

  std::vector<std::filesystem::path> targets;
  targets.reserve(kStarterFiles.size());
  for (const StarterFile &file : kStarterFiles) {
    const std::filesystem::path target = directory / file.path;
    if (!force && std::filesystem::exists(target, ec)) {
      if (ec) {
        return std::unexpected(
            BuildError{"can't inspect '" + target.string() + "': " +
                       ec.message()});
      }
      return std::unexpected(
          BuildError{"refusing to overwrite '" + target.string() +
                     "'; pass --force to replace starter files"});
    }
    targets.push_back(target);
  }

  std::vector<std::filesystem::path> written;
  written.reserve(targets.size());
  for (size_t index = 0; index < targets.size(); ++index) {
    const std::expected<void, BuildError> result =
        writeFileAtomic(targets[index], kStarterFiles[index].content);
    if (!result) {
      return std::unexpected(result.error());
    }
    written.push_back(targets[index]);
  }
  return written;
}

} // namespace s3g
