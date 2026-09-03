# S3G | Simple Static Site Generator

A static site generator written in C++23.

Builds websites from a YAML config and HTML snippets. Features a `--doctor` mode that catches broken links, accessibility issues, and dead template references.

> This project is in early development. The core workflow is stable-ish, but the config format and template syntax may still change.

## Index

1. [Features](#features)
2. [Installing](#installing)
3. [How it works](#how-it-works)
4. [Quick start](#quick-start)
5. [Templates](#templates)
6. [Config](#config)
7. [The `--doctor` mode](#the-doctor-mode)
8. [Roadmap](#roadmap)
9. [Bugs](#bugs)
10. [License](#license)

## Features

- YAML config defines pages, navigation, and element composition
- HTML snippets with {{value}}, {{#when}}, {{#each}}
- Scope chain for variable lookup in nested elements
- Prose from Markdown (CommonMark + tables via md4c) or plain text files
- `--doctor` mode for issues with links, metadata, basic accessibility, and templates
- Everything is in memory before writing, failed builds leave no output
- JSON-LD and OpenGraph meta generation (basic)
- Internal link detection in HTML, YAML values, and Markdown prose
- Accessibility checks: html-lang, heading-hierarchy, img-alt,
empty-link, missing-title, viewport-scaling, input-label,
duplicate-id
- `--dump-tree` for debugging the frame tree

## Installing

So far no builds are provided, you need to compile this project yourself. I plan on releasing a build for every 0.x.0 version. 

### Requirements:

- CMake 3.25+
- C++23 compiler (Clang 18+, others will work but you will need to fix my CMake)
- Ninja

This project also uses ![glaze](https://github.com/stephenberry/glaze.git), ![md4c](https://github.com/mity/md4c.git), ![lexbor](https://github.com/lexborisov/lexbor.git), ![CLI11](https://github.com/CLIUtils/CLI11.git) and ![doctest](https://github.com/doctest/doctest.git). They are downloaded at configure time with `FetchContent`.

Compatible with: only linux at the moment (and probably some BSDs). MacOs and Windows is untested, but has a decent chance of running as is; I'm gonna start testing them sometime before 0.1.0.

### Build:

```bash
git clone ssh://git@codeberg.org/Fifrok/S3G.git
cd s3g
cmake --preset debug #or release
cmake --build --preset debug #or release
```

Binary will be at `build/debug/s3g` or `build/release/s3g`.

## How it works

1. scan: finds all `.html` files in `--templates`
2. parse: reads the YAML config and turns it into a site definition
3. compile: parses each snippet template into an AST
4. build: converts elements into a frame tree, loads prose files and assembles `{{slot }}`s
5. render: walks each page's frame tree resolving values, slots, conditionals, and loops through the scope chain
6. audit: checks for broken links, missing metadata, unused `{{value}}`s and `{{slot }}`s, and accessibility issues
7. output: writes rendered pages and copies static files (first into a temp file, then renames. Failed builds leave no output)

The way you define a site in this project is best suited for small sites, or ones that have a lot of repeating structure. Anything past ~10 pages will be tedious to make and maintain.

## Quick start

For a more detailed guide check out the docs (the `./site` in this repo, I swear I will get around to making Forgejo Pages out of them someday)

Create three snippets:

```html
<!-- templates/page.html -->
<!DOCTYPE html>
<html lang="en">
<head><title>{{title}}</title></head>
<body>{{slot body}}</body>
</html>
```

```html
<!-- templates/hero.html -->
<section class="hero">
  <h1>{{title}}</h1>
  <p>{{subtitle}}</p>
</section>
```

```html
<!-- templates/paragraph.html -->
<p>{{text}}</p>
```

Write a config:

```yaml
title: My Site
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: hero
        title: Hello
        subtitle: This is my site.
      - snippet: paragraph
        text: Built with S3G.
```

Run:

```bash
s3g # This will render the site to ./site/index.html
```

Full usage example:

```bash
s3g --templates ./templates --input config.yaml --output ./site --static ./static --prose ./prose
```

These are the defaults: `./templates`, `./config.yaml`, `./site`, `./static`, `./prose`.

## Templates

Every `.html` file in `--templates` is a snippet. The filename stem
is the snippet name, 

Syntax:

| Tag | What it does |
|-----|-------------|
| `{{name}}` | Replaced with value. Missing values collapse to empty text. |
| `{{slot name}}` | Named structural slot, this renders child elements. |
| `{{#when name}}...{{/when}}` | It's a basic conditional, renders the body when `name` is set and non-empty. ("", "0" and "false" are treated as empty) |
| `{{#each name}}...{{/each}}` | Loops over a list defined under `.lists` in config. |
| `{{prose}}` | This is replaced with contents of a file, set with `from` in config. The file is parsed based on extension and rendered to HTML |

Blocks can nest. Mismatched or unclosed blocks abort the build.

### Scope chain:

Value lookup walks from the innermost element to the outermost. A child element inherits parent values but can override them, it won't inherit for sibling values.

### Escaping:

Values from YAML are HTML escaped (I'm going to make an unsafe value tag at some point, that has no escaping), a value that contains `{{` is inserted literally and not parsed as a tag.

## Config

Top-level keys:

| Key | Required | Description |
|-----|----------|-------------|
| `title` | yes | Site title. Becomes `{{siteTitle}}` in templates. |
| `url` | no | Canonical URL for JSON-LD. |
| `jsonLd` | no | Generate JSON-LD script tag. Default: `false`. |
| `openGraph` | no | Generate OpenGraph meta tags. Default: `false`. |
| `nav` | no | Navigation links. Each entry: `text` + `href`. |
| `slots` | no | Site-wide shared slots. |
| `pages` | yes | List of pages. |

Page keys:

| Key | Required | Description |
|-----|----------|-------------|
| `path` | yes | Output filename (`.html` or `.htm`). |
| `title` | yes | Page title. Becomes `{{title}}` in templates. |
| `date` | no | ISO 8601 date (YYYY-MM-DD). |
| `description` | no | Page description. |
| Any scalar | no | Custom key-value pairs available as template values. |
| `elements` | yes | List of elements. |
| `slots` | no | Page-level slots (override site-wide slots). |

Element keys:

| Key | Required | Description |
|-----|----------|-------------|
| `snippet` | yes | Snippet name to render. |
| `from` | no | Path to prose file (relative to `--prose`). |
| values | no | Key-value pairs passed to the snippet. |
| `lists` | no | Named lists for `{{#each}}` loops. |
| `slots` | no | Named child element slots. |

List entry keys:

| Key | Required | Description |
|-----|----------|-------------|
| `name` | no | Injected as `{{name}}` in loop body. |
| `data` | no | Key-value pairs available in loop body. |

Though the parser I used isn't full YAML 1.2, anchors and aliases still work for value reuse:

```yaml
- snippet: hero
  subtitle: &tagline My site tagline.
- snippet: footer
  text: *tagline
```

I have reserved a couple of slot names for the generator: `body`, `navbar`, `navLinks`. I'm currently thinking of user friendly ways to do away with them (and the other magic names I'm using)


## The --doctor mode

Audits the site without writing any output files (it's in-memory).

```bash
s3g --doctor
```

Checks:

* Links; broken internal links in nav entries, element values, and prose
* Metadata; missing description/date, invalid ISO 8601 dates
* Template soundness; values referenced in snippets but never provided, values provided but never referenced, unused slots
* Accessibility; missing `lang`, `alt`, `title`, `label`, skipped heading levels, duplicate IDs, viewport scaling issues

Example output:

```
s3g doctor, site status report
  2 pages rendered

  6 template soundness finding(s)
    index.html: Page has no description
    index.html: Page has no date
    getting-started.html: Page has no description
    getting-started.html: Page date 'not-a-date' is not a valid ISO 8601 date (YYYY-MM-DD)
    nav: broken link -> about.html
    getting-started.html: broken link -> /docs/missing.html
    index.html:1:1 [html-lang] error: <html> missing lang attribute
    index.html:5:1 [heading-hierarchy] warning: heading level skipped (h1 to h3) (rendered output)
    index.html:6:1 [img-alt] error: <img> missing alt attribute (rendered output)
    index.html:1:1 [missing-title] error: document missing <title>
    getting-started.html:1:1 [html-lang] error: <html> missing lang attribute
    getting-started.html:1:1 [missing-title] error: document missing <title>
    config: value 'date' is never referenced
    config: value 'description' is never referenced
    config: value 'jsonLd' is never referenced (add {{jsonLd}} to page.html or disable it in the config)
    config: value 'siteTitle' is never referenced
    config: slot 'navLinks' is never referenced
    config: slot 'navbar' is never referenced

2 link error(s), 4 metadata warning(s), 5 accessibility error(s), 1 accessibility warning(s)

```

Exits non-zero if any link errors or accessibility errors are found.


## Roadmap

* [ ] Snippet schemas; field declarations, config validation, JSON Schema
* [ ] Optional incremental builds; only regenerate pages affected by changes
* [ ] Multi-target output; RSS/Atom, `sitemap.xml`, `search.json`
* [ ] Localization support
* [ ] Some starter templates with custom CSS


## Bugs

If you want to report a bug to me, please include:

* What commit you compiled (or if you have a release; `s3g --version` output)
* Compiler you used and it's version
* Minimal config that reproduces the issue (or, if you can't make a minimal config to reproduce the issue; the whole setup you found the issue with)

## License

MIT, see [LICENSE](LICENSE).
