## Build from source

The only way to get S3G is building it yourself. You'll need CMake and a C++23 compiler. A build will be published every 0.x.0 version.

```bash
git clone https://codeberg.org/Fifrok/s3g.git
cd s3g
cmake --preset release
cmake --build --preset release
```

The binary will be at `build/release/s3g`.

## Create your first site

You need a directory structure like this:

```
my-site/
├── config.yaml
├── templates/
│   ├── page.html
│   └── hero.html
```

Here's a minimal `config.yaml` to get you going:

```yaml
title: My Site
jsonLd: true
openGraph: true

nav:
  - text: Home
    href: index.html

pages:
  - path: index.html
    title: Home
    elements:
      - snippet: hero
        title: Hello World
```

You'll need two snippets to start. `templates/page.html` is the outer wrapper, every page gets rendered inside it:

```html
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <title>{{siteTitle}} - {{title}}</title>
  {{jsonLd}}
  {{openGraph}}
</head>
<body>
  {{slot navbar}}
  <main>
    {{slot body}}
  </main>
</body>
</html>
```

This is how the `hero` snippet referenced in the config might look:

```html
<section>
  <h1>{{title}}</h1>
</section>
```

## Required snippets

A few names are reserved and have special meaning:

- `page` is required. The outer wrapper for every page. Must contain `{{slot body}}`, and should contain `{{slot navbar}}`. If you don't provide these, things will break in confusing ways.
- `navbar` is required if `nav` has entries. It renders the navigation bar, and must contain `{{slot navLinks}}`.
- `link` is required if `nav` has entries. It renders each navigation link with `{{text}}` and `{{href}}`.

## Build the site

```bash
s3g --templates ./templates --input config.yaml --output ./site
```

Open `site/index.html` in your browser.

Any CSS, images, or other static files go in `./static` by default, they get copied as-is into the output (including file structure).

## CLI options

| Flag | Default | Description |
|------|---------|-------------|
| `--templates`, `-t` | `./templates` | Directory containing `.html` snippet files. |
| `--input`, `-i` | `./config.yaml` | Path to the YAML site config. |
| `--output`, `-o` | `./site` | Output directory for rendered pages. |
| `--static`, `-s` | `./static` | Directory copied verbatim into output. |
| `--prose` | `./prose` | Directory containing prose content files (`.md`, `.txt`). |
| `--doctor` | off | Renders pages in memory and checks links, metadata, template soundness and basic accessibility. |
| `--dump-tree` | off | Parse config and prose, print the resolved element/value tree to stdout and exit. Mutually exclusive with `--doctor`. |
| `--quiet` | off | Suppress progress output (errors and warnings still print to stderr). This is for using s3g in a script. |
| `--help`, `-h` | - | Print help and exit. |
| `--version` | - | Print version and exit. |

### What `--doctor` checks

The doctor mode renders every page in memory without writing anything to disk, then runs four passes:

- Link checking; verifies every nav link and element value ending in `.html` or `.htm` points to a defined page. Also checks links inside prose files (markdown `[text](url)` links).
- Metadata warnings; warns when a page is missing `description` or `date`, or when `date` isn't a valid ISO 8601 date (YYYY-MM-DD).
- Template soundness; compares every variable name referenced across your snippets against everything the config provides. Referenced but never provided names (a typo like `{{authr}}`) and provided but never referenced keys (unused element values, unused page-level extras).
- Accessibility audit; parses each rendered page with lexbor and checks:

| Rule | Severity | What it catches |
|------|----------|-----------------|
| `html-lang` | error | `<html>` missing `lang` attribute |
| `heading-hierarchy` | warning | Skipped heading levels |
| `img-alt` | error | `<img>` missing `alt` attribute |
| `empty-link` | warning | `<a>` with no visible text content |
| `missing-title` | error | Document missing `<title>` |
| `viewport-scaling` | error | Viewport disables user scaling |
| `input-label` | warning | `<input>` without associated `<label>` |
| `duplicate-id` | error | Duplicate `id` attributes on a page |

`--doctor` exits with a non-zero code when link errors or accessibility errors are found, so it may be used in CI pipelines. Metadata and soundness findings are warnings only, they don't fail the run.
