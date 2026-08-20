Everything about your site lives in a single YAML file. One thing to keep in mind: all paths are relative to wherever you run s3g from.

## Site metadata

```yaml
title: My Site
url: https://example.com
```

| Field | Required | Description |
|-------|----------|-------------|
| `title` | Yes | Used as `{{siteTitle}}` in templates and in the `<title>` tag. |
| `url` | No | Site base URL. Needed for JSON-LD structured data when `jsonLd` is enabled. If you're going to use JSON-LD you should set this; otherwise the structured data won't have a proper URL. |

## Structured data

```yaml
jsonLd: true
openGraph: true
```

| Field | Default | Description |
|-------|---------|-------------|
| `jsonLd` | `false` | Inject a `<script type="application/ld+json">` block into each page. Uses `date`, `description`, and `url` when present. `page.html` must contain a `{{jsonLd}}` placeholder when this field is set to `true`. |
| `openGraph` | `false` | Inject `<meta property="og:...">` tags into each page. Uses `title` and `description`. `page.html` must contain an `{{openGraph}}` placeholder when this field is set to `true`. |

I'd recommend enabling both if you care about SEO. They won't hurt anything if you don't need them, but they will help search engines understand your pages.

If you enable `jsonLd` or `openGraph`, make sure `page.html` contains the corresponding `{{jsonLd}}` or `{{openGraph}}` placeholders. Running `--doctor` will warn you if they're missing.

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

A few names are reserved and have special meaning:

- `page` is required. It acts as the outer wrapper for every page. Must contain `{{items}}` and `{{navbar}}`.
- `navbar` is required if `nav` has entries. Renders the navigation bar. Must contain `{{items}}`.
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

Pages have a few fields you need to know about:

| Field | Required | Description |
|-------|----------|-------------|
| `path` | Yes | Output filename (e.g. `about.html`). Must be unique across pages and end in `.html` or `.htm`. |
| `title` | Yes | Page title, available as `{{title}}` in templates. |
| `date` | No | ISO date string. Used in JSON-LD structured data and available as `{{date}}` in templates. |
| `description` | No | Page description. Used in JSON-LD and OpenGraph meta tags, available as `{{description}}` in templates. |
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

Any key you throw on an element (other than the reserved ones) becomes a template variable. So if you write `title: Fast`, you get `{{title}}` inside your snippet.

## Lists

Lists are used with `{{#each}}` loops. You can define them under `lists` on an element:

```yaml
- snippet: featureList
  lists:
    features:
      - data:
          text: First feature
      - data:
          text: Second feature
```

Each entry has a `data` map, its keys become `{{key}}` values inside the loop. You can also add an optional `name` field if you need it.

## YAML reuse

The config is real YAML, so anchors and aliases work:

```yaml
- snippet: hero
  subtitle: &tagline A small static site generator.
- snippet: footer
  text: *tagline
```

Good for repeated values, but not much else. See the [glaze YAML documentation](https://stephenberry.github.io/glaze/yaml/) for parser limitations; it's not full YAML 1.2
