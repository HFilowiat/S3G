# S3G

S3G compiles explicit, structured content into static sites. It targets small,
curated sites where `config.yaml` is the source of truth.

> Pre-1.0: config and template syntax may change.

## Requirements

- CMake 3.25+
- Ninja
- A C++23 compiler. Clang 18+ is tested.
- Linux is the only tested platform. macOS and Windows are untested.

Dependencies are fetched at configure time with `FetchContent`:
[glaze](https://github.com/stephenberry/glaze), [md4c](https://github.com/mity/md4c),
[CLI11](https://github.com/CLIUtils/CLI11), [doctest](https://github.com/doctest/doctest).

## Build

```bash
git clone ssh://git@codeberg.org/Fifrok/S3G.git
cd S3G
cmake --preset release
cmake --build --preset release
```

The binary is written to `build/release/s3g`.

Build the docs from the repository root with no flags:

```bash
build/release/s3g
build/release/s3g --doctor
```

## Quick start

Create a starter site:

```bash
s3g init my-site
cd my-site
s3g
s3g --doctor
```

The starter includes pages, snippets, Markdown prose, a stylesheet, and a sitemap.

For live reload while editing:

```bash
s3g --serve
```

Examples live in `examples/`.

### Manual setup

Create snippets before `config.yaml`.

Create `templates/page.html`:

```html
<!DOCTYPE html>
<html lang="en">
<head>
  <title>{{siteName}} - {{title}}</title>
</head>
<body>
  {{slot body}}
</body>
</html>
```

Create `templates/hero.html`:

```html
<section class="hero">
  <h1>{{title}}</h1>
  <p>{{subtitle}}</p>
</section>
```

Create `templates/paragraph.html`:

```html
<p>{{text}}</p>
```

Create `config.yaml`:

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

Build:

```bash
s3g
```

This writes `site/index.html`.

Defaults:

```text
templates: ./templates
config:    ./config.yaml
output:    ./site
static:    ./static
prose:     ./prose
```

## The `--doctor` mode

`--doctor` audits without writing output:

```bash
s3g --doctor
```

It checks:

- broken links in navigation, element values, prose, rendered layouts, and static assets
- missing descriptions, missing dates, and invalid ISO dates
- template values and slots referenced but never provided
- values and slots provided but never referenced
- orphan prose files not referenced by the config
- feed and sitemap configuration problems

Findings are split by severity:

- **Errors** make the generated output invalid and always fail the build. Broken
  links, direct missing template values, missing `body` slots, invalid dates, and
  feed/sitemap validation failures are errors.
- **Warnings** describe valid output with quality or maintenance issues:
  missing optional metadata, unused custom values or slots, orphan prose, and
  malformed previous manifests.

Broken link findings include hints. A nested page using a raw `style.css` URL is
told to use `{{rootPrefix}}style.css`. A typo such as `abuot.html` suggests the
nearest existing filename.

A normal build audits before writing. Errors, or warnings under `--strict`,
stop the build before output is written.

`--doctor` exits with a failure code on errors, or on warnings when `--strict` is passed.

## Inspecting the site graph

Two modes expose the graph without writing output:

```bash
s3g --graph > graph.json
s3g --explain blog/hello.html
```

`--graph` prints deterministic JSON containing:

- pages, page kinds, tags, and layout/snippet inputs
- collection membership and order
- taxonomy terms and their entries
- navigation links
- feed and sitemap membership
- generated outputs and referenced prose

`--explain` describes one page:

- origin and metadata
- layout, element snippets, and prose inputs
- collection position
- previous/next entries
- related entries
- taxonomy term URLs
- output, feed, and sitemap membership

Both modes read the config, build the graph, and exit without writing site output.

## Limitations

- Raw URLs written directly in templates are not rewritten. Use `{{rootPrefix}}`
  for static assets and nav `{{url}}` for navigation in shared layouts.
- No front matter or collection discovery from directories.
- No search, sidebar tree, heading anchors, syntax highlighting, or docs versioning.
- No CSS/JS bundling, fingerprinting, minification, or image optimization.

## Roadmap

Next:

- search and a template contract and schema layer
- input hashes for `--changed` and `--verify`

Later:

- additional outputs such as JSON Feed and `search.json`
- localization

## License

MIT. See [LICENSE](LICENSE).
