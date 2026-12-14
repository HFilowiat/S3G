Site structure in S3G is meant to be defined mainly by the YAML config file.

## Site metadata

```yaml
title: My Site
url: https://example.com
language: en
author: Jane Doe
description: Notes on C++ and static sites.
image: https://example.com/social-card.png
dateFormat: "{day} {monthName} {year}"
```

| Field | Required | Description |
|-------|----------|-------------|
| `title` | Yes | Site title. Available as `{{siteName}}` in templates. |
| `url` | No | Absolute site base URL. Required for feeds and sitemaps. Used for `{{siteUrl}}`, `{{canonicalUrl}}`, JSON-LD, and OpenGraph. |
| `language` | No | Language tag, default `en`. Available as `{{language}}`. |
| `author` | No | Default author. Used when a page or collection entry has no `author` of its own, and required for a feed. |
| `description` | No | Site description. Used as the feed subtitle and in generated metadata; it is not injected as a page value. |
| `image` | No | Absolute `http`/`https` image URL. Used as the JSON-LD image and `og:image`. Must not be empty when present. |
| `dateFormat` | No | Display format for `{{dateDisplay}}`. Default: `"{day} {monthName} {year}"`. |

### Date format

`dateFormat` is a literal string with these tokens:

| Token | Output |
|-------|--------|
| `{year}` | Four digit year, e.g. `2026` |
| `{month}` | Zero padded month, e.g. `11` |
| `{day}` | Zero padded day, e.g. `01` |
| `{monthName}` | Full English month, e.g. `November` |
| `{monthShort}` | Short English month, e.g. `Nov` |
| `{weekdayName}` | Full English weekday, e.g. `Sunday` |
| `{weekdayShort}` | Short English weekday, e.g. `Sun` |

Unknown tokens fail config parsing. Literal braces are not supported; `{` always starts a token. Dates are plain calendar dates, so output does not depend on the machine locale or timezone.

`{{dateIso}}` always contains the raw `YYYY-MM-DD` date, regardless of `dateFormat`. `{{dateDisplay}}` is empty when a page has no date.

## Structured data

```yaml
jsonLd: true
openGraph: true
```

| Field | Default | Description |
|-------|---------|-------------|
| `jsonLd` | `false` | Injects a `<script type="application/ld+json">` block into each page. `page.html` must contain a `{{jsonLd}}` placeholder when this field is set to `true`. |
| `openGraph` | `false` | Injects `<meta property="og:...">` tags into each page. `page.html` must contain an `{{openGraph}}` placeholder when this field is set to `true`. |

The generated structured data depends on the page kind:

| Page kind | JSON-LD `@type` | OpenGraph `og:type` |
|-----------|-----------------|---------------------|
| Standalone page | `WebPage` | `website` |
| Collection entry | `BlogPosting` | `article` |
| Taxonomy term (future) | `CollectionPage` | `website` |
| Pagination (future) | `CollectionPage` | `website` |

`BlogPosting` includes the entry headline, description, `datePublished`/`dateModified`, author, publisher, canonical URL, language, tags as keywords, and the site image when configured. OpenGraph article output also adds `article:published_time`, `article:modified_time`, `article:author`, and one `article:tag` per tag. Field and tag order are fixed; tags are sorted by display name for metadata and by slug in the feed.

If you enable `jsonLd` or `openGraph`, make sure your snippets reference the corresponding `{{jsonLd}}` or `{{openGraph}}` placeholders somewhere. This is reported by `--doctor` as an enabled but unreferenced value (template soundness finding), with a hint naming the placeholder you need.

## Web outputs

A feed and sitemap are enabled by adding their config block; there is no separate boolean flag.

```yaml
url: https://example.com
author: Jane Doe

feed:
  path: feed.xml
  limit: 20
  collections: [posts]

sitemap:
  path: sitemap.xml
```

Feed fields:

| Field | Required | Default | Description |
|-------|----------|---------|-------------|
| `path` | No | `feed.xml` | Relative output path ending in `.xml`. |
| `limit` | No | `20` | Maximum number of entries. `0` means unlimited. |
| `collections` | No | all collections | Non-empty list of collection names to include. Every name must exist. |

Sitemap fields:

| Field | Required | Default | Description |
|-------|----------|---------|-------------|
| `path` | No | `sitemap.xml` | Relative output path ending in `.xml`. |

Rules:

- The site `url` must be an absolute `http` or `https` URL and must not contain a query or fragment.
- Feed paths and sitemap paths must be relative, end in `.xml`, contain no `..`, and must not collide with a page path or with each other.
- Unknown feed or sitemap keys fail parsing.
- The feed contains only collection entries. Standalone pages and drafts are excluded; `--drafts` publishes drafts before feed selection.
- Entries are sorted by date descending, then slug, then path, and `limit` is applied after sorting. This order is independent of a collection's own `sort`.
- Every selected entry needs a title, a valid ISO date, and a summary (falling back to `description`). These requirements are parse-time checks, so a feed cannot silently publish incomplete entries.
- The feed requires a non-empty site `author` and at least one selected entry. The feed `updated` value is the newest entry date, not the build time.
- The sitemap contains every published page, sorted by output path, with `<lastmod>` when the page has a date.

Both files are deterministic and end with a newline. They are recorded in the output manifest along with rendered pages and copied static files.

## Output manifest and build flags

After writing its outputs, a successful build writes `.s3g-manifest.json` at the output root. The manifest lists the sorted site-relative paths of every rendered page, the feed, the sitemap, and every copied static file.

On the next build, S3G deletes files that the previous manifest recorded but the current build did not produce, then removes empty directories. Files that were never in the manifest are not touched. A malformed previous manifest is a warning and disables stale cleanup; it becomes a failure with `--strict`.

Errors make the output invalid and always fail the build. Warnings are quality or maintenance findings and only fail under `--strict`.

| Flag | Effect |
|------|--------|
| `--strict`, `--fail-on-warnings` | Treat every warning as a build failure. Failed builds write no output. |
| `--clean` | Delete the output directory before building. This also removes files the manifest does not know about. |
| `--drafts` | Publish draft collection entries in pages, collection lists, the feed, and the sitemap. |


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

Entries accept only these two keys and anything else is rejected. In templates,
`href` is the raw config target and `url` is the same target resolved relative
to the current page. Use `{{url}}` for navigation in shared layouts.

The generator exposes navigation as a list named `nav`. Render it with `{{#each nav}}`:

```html
<nav>
  {{#each nav}}<a href="{{url}}">{{text}}</a>{{/each}}
</nav>
```

Navigation links are checked by `--doctor` like any other internal link.

## Required snippets

- `page` is required. It is the default layout for standalone pages and must contain `{{slot body}}`.

Collection layouts are snippet names too, so every layout named by a collection or entry must exist. The collection's `bodySnippet` must also exist when an entry uses `from`.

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
| `path` | Yes | Output filename (e.g. `about.html`). Must be unique across the whole site, end in `.html` or `.htm`, and be relative without any `..` components. |
| `title` | Yes | Page title, available as `{{title}}` in templates. |
| `date` | No | ISO date string (`YYYY-MM-DD`). Available as `{{date}}`, `{{dateIso}}`, and `{{dateDisplay}}`. |
| `description` | No | Page description. Used in JSON-LD and OpenGraph, available as `{{description}}` and as the fallback for `{{summary}}`. |
| `elements` | Yes | List of elements that make up the page body, and must not be empty. |
| `slots` | No | Page-level slots that override same-named shared slots. |

Standalone pages render through the `page` snippet. Collection entries choose their layout with the collection's `layout` or the entry's own `layout`.

Like elements, pages accept extra scalar keys. `author: Name` under a page makes `{{author}}` available to every element on that page. Non-scalar extras (maps, lists) are rejected during parsing.

Generated values always win over extra keys with the same name: `{{siteName}}` is the site title, `{{title}}` the page title, and so on. If you add an extra key that the generator also injects, the generated value is the one kept. The one exception is `summary` and `author`: an explicit value on a standalone page wins over the description and site-author fallbacks.

## Generated page values

Every page, standalone or collection entry, receives these values:

| Value | Source |
|-------|--------|
| `siteName` | Site `title`. |
| `title` | Page title. |
| `date` | Raw page date. |
| `dateIso` | Raw page date (`YYYY-MM-DD`). |
| `dateDisplay` | Page date formatted with the site `dateFormat`. |
| `description` | Page description. |
| `summary` | Page `summary`, or page `description` when no summary is set. |
| `author` | Page or entry author, falling back to the site `author`. |
| `language` | Site `language`. |
| `siteUrl` | Site `url`, normalized without a trailing slash. |
| `canonicalUrl` | Site `url` joined with the page path. Empty when `url` is unset. |
| `pageKind` | `standalone` or `collectionEntry`. Future taxonomy and pagination pages use `taxonomyTerm` and `pagination`. |
| `slug` | Entry slug. Only present on collection entries. |
| `collection` | Collection name. Only present on collection entries. |

`summary` and `author` are only injected when they produce a value, and an explicit `summary` or `author` on a standalone page takes precedence over the fallbacks. This keeps falsy checks such as `{{#when author}}` reliable. JSON-LD and OpenGraph add `jsonLd` and `openGraph` while their feature flags are enabled.

## Collections

Collections are named groups of explicit entries.

```yaml
collections:
  posts:
    layout: post
    bodySnippet: proseContent
    permalink: blog/{slug}.html
    sort: date-desc
    entries:
      - slug: hello-world
        title: Hello, world
        date: 2026-11-01
        description: Why I started this blog.
        summary: A short intro.
        tags: [meta, cpp]
        from: posts/hello-world.md

      - slug: static-sites
        title: Static sites are underrated
        date: 2026-11-08
        description: Why plain HTML still wins.
        tags: [static-sites]
        from: posts/static-sites.md
        layout: post-wide
```


### Collection keys

| Key | Required | Description |
|-----|----------|-------------|
| `layout` | No | Layout snippet for entries, default `page`. |
| `bodySnippet` | Yes | Snippet used to render the entry's `from` prose. It normally contains `{{prose}}`. |
| `permalink` | Yes | Output path pattern. Must contain `{slug}`, end in `.html` or `.htm`, and be relative without `..`. |
| `sort` | No | `config`, `date-desc`, `date-asc`, or `title`. Default `config`. |
| `entries` | Yes | Non-empty list of entries. |

Permalink placeholders are `{slug}`, `{collection}`, `{year}`, `{month}`, and `{day}`. Unknown placeholders fail parsing.

Collection names must be unique and must not collide with generated names such as `nav`, `tags`, `siteName`, `title`, or `date`.

### Entry keys

| Key | Required | Description |
|-----|----------|-------------|
| `slug` | Yes unless `path` is set | URL-safe identifier; no `/`, `\`, or `..`. |
| `path` | No | Explicit output path. Overrides `permalink`. |
| `title` | Yes | Entry title. |
| `date` | Yes | Valid ISO `YYYY-MM-DD` date. |
| `description` | Yes | Entry description. Also the default summary and metadata description. |
| `summary` | No | Short summary. Defaults to `description`. |
| `author` | No | Entry author. Defaults to the site `author`. |
| `layout` | No | Layout snippet. Defaults to the collection `layout`. |
| `tags` | No | List of tag strings, normalized and deduplicated. |
| `from` | No | Prose file relative to `--prose`. |
| `elements` | No | Inline elements instead of prose. |
| `draft` | No | Boolean. Draft entries are skipped unless `--drafts` is passed. |

Rules:

- `from` and `elements` are mutually exclusive, and exactly one is required.
- Extra scalar keys become page values, matching `pages:` behavior. Non-scalar extras fail.
- Duplicate slugs within a collection fail.
- Output paths must be unique across standalone pages and every collection.
- A `path` is used as-is; otherwise `permalink` is expanded.
- Sorting only affects collection lists. Page render order stays in config order.
- Dates are never compared to the current date. A published entry with a future date is still published; only `draft: true` removes it.

### Date sorting

- `config`: declaration order.
- `date-desc`: newest first, then slug, then path.
- `date-asc`: oldest first, then slug, then path.
- `title`: title ascending, then slug, then path.

## Collection lists

Every collection is exposed as a list named after it on every page. Render a post index from the `posts` collection like this:

```html
{{#each posts}}
<article>
  <h2><a href="{{url}}">{{title}}</a></h2>
  <time datetime="{{dateIso}}">{{dateDisplay}}</time>
  {{#when summary}}<p>{{summary}}</p>{{/when}}
  {{#each tags}}<span>{{name}}</span>{{/each}}
</article>
{{/each}}
```

Item values:

| Value | Meaning |
|-------|---------|
| `url` | Link relative to the page currently being rendered. |
| `path` | Site-relative output path. |
| `title`, `slug`, `collection` | Identity. |
| `date`, `dateIso`, `dateDisplay` | Date forms. |
| `description`, `summary`, `author` | Metadata. |
| `tags` | List of tag items with `name` and `slug`. |

Draft entries are absent from lists unless the build uses `--drafts`. Relative URLs keep links valid when the same list is rendered on pages in different directories.

## Tags

Tags are metadata in this phase. Each tag is normalized to a display name and a URL-safe slug:

1. Trim whitespace.
2. Lowercase ASCII.
3. Replace spaces and underscores with `-`.
4. Drop characters outside `[a-z0-9-]`.
5. Collapse repeated `-` and trim leading or trailing `-`.

A tag that normalizes to an empty string fails parsing. Duplicate slugs are removed, keeping the first display name.

The current page's own tags are exposed as a `tags` list, so a post layout can render them:

```html
{{#each tags}}<span class="tag">{{name}}</span>{{/each}}
```

Tag pages and tag indexes are not generated yet. Link tag pages only after that taxonomy phase lands; until then, render tags as text or spans so `--doctor` does not report broken links.

## Drafts

```yaml
- slug: work-in-progress
  title: Work in progress
  date: 2026-12-01
  description: Not ready yet.
  draft: true
  from: drafts/work-in-progress.md
```

Draft entries are validated like any other entry, but they are not published and do not appear in collection lists, the feed, or the sitemap. Passing `--drafts` includes them everywhere. An entry that is the newest draft does not affect the feed's `updated` value unless it is published.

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
| `from` | No | Path to an external prose file (`.md`) rendered into `{{prose}}`. Must be relative, must not contain `..`, and must stay inside the `--prose` directory. |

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

Only `body` is reserved for the generator. It is where a page's `elements` (or a collection entry's body) land inside the layout. Navigation is a list now, not a slot, so `navbar` and `navLinks` are ordinary names and no longer have special meaning.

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

Each entry has a `data` map; its keys become `{{key}}` values inside the loop. A list can also have an optional `name` field.

The generator adds `nav`, one list per collection, and a per-page `tags` list. `nav`, `tags`, `entries`, and `related` are reserved and cannot be used as collection names.

## YAML reuse

The config is limited YAML, but anchors and aliases work:

```yaml
- snippet: hero
  subtitle: &tagline A small static site generator.
- snippet: footer
  text: *tagline
```

This is good for some repeated values, but not much else. See the [glaze YAML documentation](https://stephenberry.github.io/glaze/yaml/) for a list of parser limitations; it's not full YAML 1.2
