# S3G | Simple Static Site Generator

A small CLI static site generator written in C++23. S3G collects `.html` snippets from a templates directory and builds a static HTML site from one YAML config. Snippets are the building blocks and the config drives which render and with what content. 

> While technically usable, this project is very early stage and not user ready.

## How it will work

1. **Templates** - every `.html` file inside `--templates` (including subdirectories) is a snippet / building block.
2. **Site config** - `--input` points to a YAML file that describes the site: title and metadata, navigation, and a list of pages whose entries can be marked to use a specific snippet as its template.
3. **Output** - the generator renders each page from the snippet building blocks and the site config into `--output`.

## Status

The pipeline is done: `--templates` and `--input` are validated, the templates directory is recursively scanned for `.html` snippets, the YAML site config is parsed, every page is rendered into `--output`, and `--static` contents are copied verbatim into the output. The generator exits with a failure if anything is missing.

Roadmap:

- [x] Coherent CLI: `--templates` for the snippet directory, `--input` for the YAML site config, `--output` for the destination, plus `--help` and `--version`
- [x] Recursively scan `--templates` for `.html` files, skipping unreadable directories
- [x] Parse the `--input` YAML site config (site metadata, navigation, page list with snippet markers) via [glaze](https://github.com/stephenberry/glaze)
- [x] Render the site: fill each page's snippets from the config and write the pages into `--output`
- [x] Copy `--static` (default `./static`) verbatim into `--output`
- [x] Test suite using doctest
- [ ] `--init`: generate default example snippets and `config.yaml`
- [ ] Ship a set of simple templates with releases, including some CSS
- [ ] CMake Release preset
- [ ] Multi-target output; render the element tree to RSS/Atom, `sitemap.xml`, JSON-LD, OpenGraph, and a `search.json` index
- [ ] Template engine: `when:` conditionals and `each:` loops (optional placeholders, one data entry to many cards)
- [ ] Snippet schemas: per-template field declarations, config validated against them, JSON Schema emitted for editor autocompletion
- [ ] localizations: per element rendering locale subdirectories (will try to introduce no new dependencies)

## Requirements

- CMake ≥ 3.25
- A C++23 compiler (Clang ≥ 18 or GCC ≥ 13)
- Ninja

## Build

```bash
cmake --preset debug
cmake --build --preset debug
```

## Tests

The testing suite uses ![doctest](https://github.com/doctest/doctest) v2.5.2 and runs through CTest.

```bash
ctest --preset debug
```

## Usage

Place `.html` snippets in `./templates`, write a `config.yaml`, and run:

```bash
./build/debug/s3g --templates ./templates --input config.yaml --output ./site
```

`--output` defaults to `./` right now, so pass it explicitly.

Files in `--static` (default `./static`) are copied verbatim into `--output`, e.g. `static/style.css` becomes `site/style.css`.

Run `./build/debug/s3g --help` for the full option list.

## YAML reuse

The config is parsed as real YAML, so anchors and aliases work for reusing values without duplicating them:

```yaml
- snippet: hero
  subtitle: &tagline A tiny static site generator written in modern C++23.
- snippet: footer
  text: *tagline
```

Merge keys (`<<:`) are not supported yet, but will be 

## Value escaping

Values from the config are substituted into templates verbatim, there is no HTML escaping. This lets fields like `description` carry markup, but means you are responsible for escaping `&`, `<`, `>` etc. in the YAML. Placeholders left unset (e.g. an `image` with no value) collapse to empty text.

## License

Dual licensing:

- `src/` - AGPL-3.0-or-later, see [LICENSE](LICENSE).
- `templates/` and `static/` - MIT, see `templates/LICENSE` and `static/LICENSE`.
