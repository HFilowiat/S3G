Site structure in S3G is meant to be defined mainly by the YAML config file.

## Site metadata

```yaml
title: My Site
url: https://example.com
```

| Field | Required | Description |
|-------|----------|-------------|
| `title` | Yes | Used as `{{siteTitle}}` in templates and in the `<title>` tag. |
| `url` | No | Site base URL. Used by JSON-LD to build each page's URL when it's set. |

## Structured data

```yaml
jsonLd: true
openGraph: true
```

| Field | Default | Description |
|-------|---------|-------------|
| `jsonLd` | `false` | Injects a `<script type="application/ld+json">` block into each page. Always sets `name` from the page title, and uses `description`, `url`, and `date` when present. `page.html` must contain a `{{jsonLd}}` placeholder when this field is set to `true`. |
| `openGraph` | `false` | Injects `<meta property="og:...">` tags into each page. Uses `title` and `description` when present, and always emits `og:type=website`. `page.html` must contain an `{{openGraph}}` placeholder when this field is set to `true`. |

If you enable `jsonLd` or `openGraph`, make sure your snippets reference the corresponding `{{jsonLd}}` or `{{openGraph}}` placeholders somewhere. This is reported by `--doctor` as an enabled but unreferenced value (template soundness finding), with a hint naming the placeholder you need.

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

Entries accept only these two keys and anything else is rejected.

Navigation is rendered through the reserved `navbar` slot: `page.html` places `{{slot navbar}}`, and the generator fills it with the `navbar` snippet whose own `{{slot navLinks}}` receives one `link` snippet per entry.

## Required snippets

A few names are reserved and have special meaning:

- `page` is required. It acts as the outer wrapper for every page. Must contain `{{slot body}}` and should contain `{{slot navbar}}`.
- `navbar` is required if `nav` has entries. Renders the navigation bar. Must contain `{{slot navLinks}}`.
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
| `path` | Yes | Output filename (e.g. `about.html`). Must be unique across pages, end in `.html` or `.htm`, and must be relative without any `..` components. |
| `title` | Yes | Page title, available as `{{title}}` in templates. |
| `date` | No | ISO date string. Used in JSON-LD and available as `{{date}}` in templates. |
| `description` | No | Page description. Used in JSON-LD and OpenGraph, available as `{{description}}` in templates. |
| `elements` | Yes | List of elements that make up the page body, and must not be empty. |

Like elements, pages accept extra scalar keys. `author: Name` under a page makes `{{author}}` available to every element on that page. Non-scalar extras (maps, lists) are rejected during parsing. If an extra key collides with a name the generator injects, the generator value is kept: `siteTitle` is always replaced, and `jsonLd`/`openGraph` are replaced whenever their features are enabled.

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
| `slots` | No | Named groups of nested elements rendered into matching `{{slot name}}` markers. |
| `lists` | No | Named lists for `{{#each}}` loops. |
| `from` | No | Path to an external prose file (`.md`, `.txt`) rendered into `{{prose}}`. Must be relative, must not contain `..`, and must stay inside the `--prose` directory. |

Any extra scalar key (string, number, or boolean) on an element becomes a template variable. So if you write `title: Fast`, you get `{{title}}` inside your snippet. Non-scalar values are rejected during parsing.

## Slots

Slots compose layouts. An element can fill another element's slots, a page can define shell slots, and the top level of the config can define slots shared by every page:

```yaml
title: Site
slots:
  footer:
    - snippet: note
      text: Shared footer note
pages:
  - path: index.html
    title: Home
    slots:
      banner:
        - snippet: note
          text: Only on the homepage
    elements:
      - snippet: section
        title: Features
        slots:
          items:
            - snippet: card
              title: Fast
```

The names `body`, `navbar` and `navLinks` are reserved for the generator and rejected in configs. `body` is where a page's `elements` land inside `page.html`.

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

Each entry has a `data` map, its keys become `{{key}}` values inside the loop. A list can also have an optional `name` field.

## YAML reuse

The config is real YAML, so anchors and aliases work:

```yaml
- snippet: hero
  subtitle: &tagline A small static site generator.
- snippet: footer
  text: *tagline
```

This is good for repeated values, but not much else. See the [glaze YAML documentation](https://stephenberry.github.io/glaze/yaml/) for parser limitations; it's not full YAML 1.2
