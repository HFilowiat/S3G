# S3G | Simple Static Site Generator

A small static site generator written in C++23, using YAML to define structure and reusable HTML snippets as building blocks.

> This project is in early development. The core workflow is stable-ish, but the config format and template syntax may still change.

## How this works

1. **Templates** - every `.html` file inside `--templates` (including subdirectories) is a snippet. Its filename stem is the snippet name; duplicate names, like `foo/card.html` and `bar/card.html` both defining `card`, are rejected when snippets are loaded
2. **Site config** - `--input` points to a YAML file that describes the site: title and metadata, navigation, and pages whose elements select snippets and provide their content.
3. **Output** - the generator renders each page from the snippet building blocks and the site config into `--output`.

## Status

**The core pipeline is implemented**: `--templates` and `--input` are validated, the templates directory is recursively scanned for `.html` snippets, the YAML site config is parsed, every page is rendered into `--output`, and `--static` contents are copied verbatim into `--output`. Pages are built by combining the snippets selected in the site configuration with their provided content.

Prose content from external markdown or plain text files can be loaded into elements using the `from` field and rendered into the place of a `{{prose}}` template slot.

### Roadmap

#### Core compiler

- [x] Recursively scan `--templates` for `.html` files, skipping unreadable directories
- [x] Parse the `--input` YAML site config (site metadata, navigation, page list with snippet markers) via [glaze](https://github.com/stephenberry/glaze)

- [x] Render the site: fill each page's snippets from the config and write the pages into `--output`
- [x] Template engine with nested snippets and scope-chain value lookup
- [x] `{{#when}}` conditionals
- [x] `{{#each}}` loops over lists
- [x] loading prose from external sources
  - [x] Prose AST for parsing different prose formats into a common representation before rendering to HTML
- [ ] Snippet schemas:
  - [ ] per-template field declarations
  - [ ] configuration validation against schemas
  - [ ] JSON Schema generation for editor autocompletion
- [ ] incremental builds, only regenerate pages affected by changes to templates, configuration or prose/content

#### Output

- [x] Copy `--static` (default `./static`) verbatim into `--output`
- [x] JSON-LD and OpenGraph
- [ ] Multi-target output; render the element tree to RSS/Atom, `sitemap.xml`, and a `search.json` index
- [ ] Localizations: per element rendering locale subdirectories (will try to introduce no new dependencies)

#### Dev experience

- [x] Coherent CLI: `--templates` for the snippet directory, `--input` for the YAML site config, `--output` for the destination, plus `--help` and `--version`
- [x] Test suite using doctest
- [ ] Ship a set of simple templates with releases, including some CSS
- [x] CMake Release preset
- [ ] Compiler-like diagnostics:
  - [ ] source file and line/column locations
  - [ ] highlighted source spans
  - [ ] contextual help for parser and validation errors
- [x] `--doctor` full site audit with accessibility checks
- [x] internal link detection (HTML and prose)
- [x] Metadata warnings for missing `description`/`date`
- [x] Template soundness report: values referenced but never provided (with snippet locations), and values/lists/config fields provided but never referenced including `{{jsonLd}}`/`{{openGraph}}`

## Requirements

- CMake ≥ 3.25
- A C++23 compiler (Clang 18+)
- Ninja

## Build

```bash
cmake --preset debug
cmake --build --preset debug
```

## Tests

The testing suite uses [doctest](https://github.com/doctest/doctest) v2.5.2 and runs through CTest.

```bash
ctest --preset debug
```

## Usage

Place `.html` snippets in `./templates`, write a `config.yaml`, and run:

```bash
./build/debug/s3g --templates ./templates --input config.yaml
```

Files in `--static` (default `./static`) are copied verbatim into `--output`, e.g. `static/style.css` becomes `site/style.css`.

If you use the `{{prose}}` template slot, pass `--prose` to set the prose directory (defaults to `./prose`):

```bash
./build/debug/s3g --templates ./templates --input config.yaml --output ./site --prose ./prose
```

Pass `--quiet` to suppress progress output (errors and warnings still print to stderr).

Run `./build/debug/s3g --help` for the full option list.

The `site/` directory in this repository is built from the project's own docs — a working example of S3G generating a documentation site.

## YAML reuse

The config is parsed as real YAML, so anchors and aliases work for reusing values without duplicating them:

```yaml
- snippet: hero
  subtitle: &tagline A tiny static site generator written in modern C++23.
- snippet: footer
  text: *tagline
```

There's some limitations to the parser used; see [glaze YAML documentation](https://stephenberry.github.io/glaze/yaml/) for details, particularly the `Limitations` section.

## Templates

Every `.html` file inside `--templates` is a snippet; each snippet can be filled with values from the config. Pages are built by combining the snippets selected in the site configuration with their provided content.

- `{{name}}` - replaced with the value `name`, unset values collapse to empty text.
- `{{slot name}}` - named structural slot; renders the elements configured under that slot name, nothing when unfilled. `body`, `navbar` and `navLinks` are reserved: the generator fills them with the page elements, the navigation bar, and its links.
- `{{siteTitle}}` and `{{title}}` - page-level values from the site title and page title.
- `{{#when key}}…{{/when}}` - renders the body only when `key` has a non-empty value or a non-empty list.
- `{{#each key}}…{{/each}}` - List data is defined under `.lists` in the config. Each entry's `data` values are accessible inside the loop body.
- `{{prose}}` - populated from an external file when the element has a `from` field. The file format is detected from extension (`.md`/`.markdown` and `.txt` supported for now). Supported markdown format is CommonMark via md4c, with table and strikethrough extensions enabled. Content is parsed into an AST and rendered to HTML.

Blocks can nest. Unmatched/mismatched/unknown block tags are parse errors and abort the build. Values are looked up through the scope chain, so a nested element can reference a value set on a parent element/on the page.

The shipped snippets use `{{#when}}` for optional fields, so an unset value doesn't leave an empty tag behind.

## Values and escaping

Values from the config are substituted into templates verbatim, there is no HTML escaping. This lets fields like `description` carry markup, but means you are responsible for escaping `&`, `<`, `>` etc. in the YAML. Placeholders left unset (e.g. an `image` with no value) collapse to empty text.

A value that itself contains `{{` is inserted literally and left untouched, it's not parsed as a placeholder.

## License

MIT, see [LICENSE](LICENSE).
