## Build from source

The only way to get S3G is building it yourself. You'll need CMake and a C++23 compiler.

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
  {{navbar}}
  <main>
    {{items}}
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

- **`page`** is required. The outer wrapper for every page. Must contain `{{items}}`, and should contain `{{navbar}}`. If you forget these, things will break in confusing ways.
- **`navbar`** is required if `nav` has entries. Renders the navigation bar. Must contain `{{items}}`.
- **`link`** is required if `nav` has entries. Renders each navigation link with `{{text}}` and `{{href}}`.

## Build the site

```bash
s3g --templates ./templates --input config.yaml --output ./site
```

Open `site/index.html` in your browser.

Any CSS, images, or other static files go in `./static` by default, they get copied as-is into the output. You don't need to worry about them unless you want custom assets, or to make your own theme (you should, I'm not a good designer).

## CLI options

| Flag | Default | Description |
|------|---------|-------------|
| `--templates`, `-t` | `./templates` | Directory containing `.html` snippet files. |
| `--input`, `-i` | `./config.yaml` | Path to the YAML site config. |
| `--output`, `-o` | `./site` | Output directory for rendered pages. |
| `--static`, `-s` | `./static` | Directory copied verbatim into output. |
| `--prose` | `./prose` | Directory containing prose content files (`.md`, `.txt`). |
| `--check` | off | Validate the site (templates, config, links, metadata) without writing output. I'd recommend running this before deploying. |
| `--doctor` | off | Full site audit: renders pages to a temp directory and checks basic accessibility. Goes further than `--check`. |
| `--quiet` | off | Suppress progress output (errors and warnings still print to stderr). Made for using s3g in a script. |
| `--version` | - | Print version and exit. |

### What `--doctor` checks

The doctor mode renders the site to a temp directory, then runs three passes:

- Link checking; verifies every nav link and element value ending in `.html` points to a defined page. Also checks links inside prose files (markdown `[text](url)` links).

- Metadata warnings; warns when a page is missing `description` or `date`.

- Accessibility audit; parses each rendered page with lexbor and checks:

| Rule | Severity | What it catches |
|------|----------|-----------------|
| `html-lang` | error | `<html>` missing `lang` attribute |
| `heading-hierarchy` | warning | Skipped heading levels (e.g. h1 → h3) |
| `img-alt` | error | `<img>` missing `alt` attribute |
| `empty-link` | warning | `<a>` with no visible text content |
| `missing-title` | error | Document missing `<title>` |
| `viewport-scaling` | error | Viewport disables user scaling |
| `input-label` | warning | `<input>` without associated `<label>` |
| `duplicate-id` | error | Duplicate `id` attributes on a page |

It also warns if `page.html` is missing `{{jsonLd}}` or `{{openGraph}}` placeholders when those features are enabled in config.

`--doctor` exits with a non-zero code when link errors or accessibility errors are found, so it may be used in CI pipelines.
