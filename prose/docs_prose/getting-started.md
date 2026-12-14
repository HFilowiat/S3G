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

The fastest way to start is the starter scaffold:

```bash
s3g init my-site
cd my-site
s3g
s3g --doctor
```

That creates a buildable site with pages, snippets, Markdown prose, a
stylesheet, and a sitemap. It is a normal S3G site, so you can edit every file.

Complete examples are in `examples/handbook` and `examples/catalog` in the
repository.

The manual breakdown below shows the individual pieces.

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
<html lang="{{language}}">
<head>
  <meta charset="UTF-8">
  <title>{{siteName}} - {{title}}</title>
  {{jsonLd}}
  {{openGraph}}
</head>
<body>
  <nav>
    {{#each nav}}<a href="{{url}}">{{text}}</a>{{/each}}
  </nav>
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

- `page` is required. It is the default layout for standalone pages and must contain `{{slot body}}`.
- Collection layouts are snippet names too. Every layout named by a collection or entry must exist.
- A collection's `bodySnippet` must exist when an entry uses `from`. It normally contains `{{prose}}`.

The layout is chosen per page, so a post can render through `post.html` while the homepage renders through `page.html`.

## Build the site

```bash
s3g --templates ./templates --input config.yaml --output ./site
```

Open `site/index.html` in your browser.

Any CSS, images, or other static files go in `./static` by default, they get copied as-is into the output (including file structure).

## Add a blog

Collections declare blog entries explicitly in `config.yaml`. Add a `collections` section and the generator turns each entry into a normal page:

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
        tags: [meta, cpp]
        from: hello-world.md
```

`post.html` is the entry layout and `proseContent.html` renders the Markdown body through `{{prose}}`. On the homepage, loop over the generated `posts` list:

```html
{{#each posts}}
<article>
  <h2><a href="{{url}}">{{title}}</a></h2>
  <time datetime="{{dateIso}}">{{dateDisplay}}</time>
  {{#when summary}}<p>{{summary}}</p>{{/when}}
</article>
{{/each}}
```

Entries marked `draft: true` are skipped until you build with `--drafts`. See the config reference for collection keys, entry keys, sorting, dates, and tags.

## Add a feed and sitemap

Both outputs are enabled by adding their block to the top level of the config. They need an absolute site URL:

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

The feed selects published collection entries, newest first, and the sitemap lists every published page. Neither file contains a build timestamp, so rebuilding an unchanged site produces byte-identical XML. The feed only works when at least one collection entry is published; drafts need `--drafts` to be selected.

Every successful build also writes `.s3g-manifest.json` at the output root. On the next build S3G removes files recorded by the previous manifest that are no longer produced, while leaving unknown files alone. Use `--clean` for a full rebuild and `--strict` to turn warnings into failures. See the config reference for the complete rules.

## CLI options

| Flag | Default | Description |
|------|---------|-------------|
| `--templates`, `-t` | `./templates` | Directory containing `.html` snippet files. |
| `--input`, `-i` | `./config.yaml` | Path to the YAML site config. |
| `--output`, `-o` | `./site` | Output directory for rendered pages. |
| `--static`, `-s` | `./static` | Directory copied verbatim into output. |
| `--prose` | `./prose` | Directory containing prose content files (`.md`). |
| `--doctor` | off | Renders pages in memory and checks links, metadata and template soundness. |
| `--serve` | off | Builds, serves and watches the output directory. |
| `--host HOST` | `127.0.0.1` | Host to bind for `--serve`. |
| `--port PORT` | `8080` | Port to bind for `--serve`. |
| `--graph` | off | Prints the site graph as deterministic JSON and exits without writing output. |
| `--explain PATH` | - | Describes one page's origin, inputs and relationships, then exits. |
| `init PATH` | - | Creates a starter site and exits. |
| `--drafts` | off | Include collection entries marked `draft: true`. |
| `--strict`, `--fail-on-warnings` | off | Treat every warning as a build failure. Failed builds write no output. |
| `--clean` | off | Delete the output directory before building. |
| `--quiet` | off | Suppress progress output (errors and warnings still print to stderr). This is for using s3g in a script. |
| `--help`, `-h` | - | Print help and exit. |
| `--version` | - | Print version and exit. |

### Live server

```bash
s3g --serve
```

`--serve` builds the site, serves `--output`, and watches the config, templates,
prose, and static directories. HTML responses include a small reload script, so
the browser refreshes after a successful rebuild.

`--serve` composes with the audit:

```bash
s3g --serve --doctor
s3g --serve --strict
s3g --serve --doctor --strict
```

- `--doctor` prints the full audit report after each rebuild.
- `--strict` blocks output updates when warnings appear.
- Failed builds keep serving the last good output.
- Errors and warnings appear in a browser overlay.

Use `--host` and `--port` to change the bind address:

```bash
s3g --serve --host 0.0.0.0 --port 9000
```

### What `--doctor` checks

The doctor mode renders every page in memory without writing anything to disk, then runs five passes:

- Link checking; verifies navigation, element values, prose links, and links/assets in rendered layouts. Pages, the feed, the sitemap, and copied static files all count as valid targets.
- Metadata; warns when a page is missing `description` or `date`, and reports an error when a present `date` isn't a valid ISO 8601 date (YYYY-MM-DD). Collection entry dates and descriptions are required at parse time.
- Template soundness; compares every variable name referenced across your snippets against everything the config provides. Referenced but never provided names (a typo like `{{authr}}`) and provided but never referenced keys (unused element values, unused page-level extras). Collection names, generated lists, and page tags count as provided.
- Orphan prose; reports files under `--prose` that no config element or collection entry references. Draft entries count as references, because their prose is still declared in the config.
- Feed and sitemap checks; missing or invalid site URL, empty feed selection, missing author, colliding output paths, and entries without a title, valid date, or summary.

Errors make the output invalid and always fail the build. Warnings are quality or maintenance findings and only fail under `--strict`.

Broken-link findings include hints. A nested page using a raw `style.css` URL is told to use `{{rootPrefix}}style.css`; a typo such as `abuot.html` suggests the nearest existing filename.

`--doctor` exits with a non-zero code when errors are found, so it may be used in CI pipelines. Missing optional metadata, unused config values or slots, orphan prose and feed/sitemap findings are warnings by default. Pass `--strict` to make warnings fail the run.

### Inspecting the graph

```bash
s3g --graph > graph.json
s3g --explain blog/hello.html
```

`--graph` prints deterministic JSON with pages, collection order, taxonomy terms, navigation, feed and sitemap membership, outputs, and referenced prose.

`--explain` describes one page: its origin, layout and snippet inputs, prose inputs, collection position, previous/next entries, related entries, taxonomy term URLs, and output membership.

Both modes build the graph but write no site output. They do not require a templates directory.
