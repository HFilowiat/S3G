The site config is a single YAML file that describes the entire site. All paths are relative to the working directory.

## Site metadata

```yaml
title: My Site
url: https://example.com
```

| Field | Required | Description |
|-------|----------|-------------|
| `title` | Yes | Used as `{{siteTitle}}` in templates and in the `<title>` tag. |
| `url` | No | Reserved for future use (RSS, sitemap, canonical URLs). |

## Navigation

```yaml
nav:
  - text: Home
    href: index.html
  - text: About
    href: about.html
```

Each entry has:

| Field | Required | Description |
|-------|----------|-------------|
| `text` | Yes | Link label. |
| `href` | Yes | Target page path (must match a page's `path`). |

Navigation is rendered by the `{{navbar}}` slot in `page.html`.

## Required snippets

Some snippet names are reserved by the renderer:

- **`page`** is required. The outer wrapper for every page. Must contain `{{items}}` and `{{navbar}}`.
- **`navbar`** is required if `nav` has entries. Renders the navigation bar. Must contain `{{items}}`.
- `link` is required if `nav` has entries. Renders each navigation link with `{{text}}` and `{{href}}`.

## Pages

```yaml
pages:
  - path: index.html
    title: Home
    elements:
      - snippet: hero
        title: Welcome
```

Each page has:

| Field | Required | Description |
|-------|----------|-------------|
| `path` | Yes | Output filename (e.g. `about.html`). Must be unique across pages. |
| `title` | Yes | Page title, available as `{{title}}` in templates. |
| `date` | No | ISO date string. Parsed but not yet available in templates. |
| `description` | No | Page description. Parsed but not yet available in templates. |
| `elements` | Yes | List of elements that make up the page body. |

## Elements

Each element selects a snippet and provides its content:

```yaml
- snippet: card
  title: Fast
  link: about.html
  description: Written in C++23.
```

| Field | Required | Description |
|-------|----------|-------------|
| `snippet` | Yes | Name of the template snippet (filename without `.html`). |
| `items` | No | Nested child elements rendered into `{{items}}`. |
| `lists` | No | Named lists for `{{#each}}` loops. |
| `from` | No | Path to an external prose file (`.md`, `.txt`) rendered into `{{prose}}`. Must be relative, must not contain `..`, and must stay inside the `--prose` directory. |

Any scalar key on an element that isn't `snippet`, `items`, `lists`, or `from` is treated as a template value and accessible as `{{key}}` in the snippet.

## Lists

Lists are used with `{{#each}}` loops. Define them under `lists` on an element:

```yaml
- snippet: featureList
  lists:
    features:
      - data:
          text: First feature
      - data:
          text: Second feature
```

Each entry has a `data` map whose keys become `{{key}}` values inside the loop body. Entries also support an optional `name` field that becomes available as `{{name}}` inside the loop body.

## YAML reuse

The config is real YAML, so anchors and aliases work:

```yaml
- snippet: hero
  subtitle: &tagline A small static site generator.
- snippet: footer
  text: *tagline
```

See the [glaze YAML documentation](https://stephenberry.github.io/glaze/yaml/) for parser limitations.
