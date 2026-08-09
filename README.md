# S3G | Simple Static Site Generator

A small CLI static site generator written in C++23. S3G reads a templates directory, recursively collects the `.html` files inside it, and builds a static HTML site from a user-provided YAML config.

> Very early-stage, not user ready.

## How it will work

1. **Templates** - every `.html` file inside `--templates` (including subdirectories) is a snippet / building block.
2. **Site config** - `--input` points to a YAML file that describes the site: title and metadata, navigation, and a list of pages whose entries can be marked to use a specific snippet as its template.
3. **Output** - the generator renders each page from the snippet building blocks and the site config into `--output`.

## Status

The pipeline is done: `--templates` and `--input` are validated, the templates directory is recursively scanned for `.html` snippets, the YAML site config is parsed, and every page is rendered into `--output`. The generator exits with a failure if anything is missing or nothing is found.

Roadmap:

- [x] Coherent CLI: `--templates` for the snippet directory, `--input` for the YAML site config, `--output` for the destination, plus `--help` and `--version`
- [x] Recursively scan `--templates` for `.html` files, skipping unreadable directories
- [x] Parse the `--input` YAML site config (site metadata, navigation, page list with snippet markers) via [glaze](https://github.com/stephenberry/glaze)
- [x] Render the site: fill each page's snippets from the config and write the pages into `--output`
- [ ] `--init`: generate default example snippets and `config.yaml`
- [ ] Ship a set of simple templates with releases, including some CSS
- [ ] CMake Release preset

## Requirements

- CMake ≥ 3.25
- A C++23 compiler (Clang ≥ 18 or GCC ≥ 13)
- Ninja

## Build

```bash
cmake --preset debug
cmake --build --preset debug
```

## Usage

Place `.html` snippets in `./templates`, write a `config.yaml`, and run:

```bash
./build/debug/s3g --templates ./templates --input config.yaml --output ./site
```

`--output` defaults to `./` right now, so pass it explicitly.

Run `./s3g --help` for the full option list.

## License

Dual licensing:

- `src/` - AGPL-3.0-or-later, see [LICENSE](LICENSE).
- `templates/` and `static/` - MIT, see `templates/LICENSE` and `static/LICENSE`.
