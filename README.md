# S3G | Simple Static Site Generator

A minimal CLI static site generator written in C++23. S3G reads a templates directory, recursively collects the `.html` files inside it, and builds a static HTML site from a user-provided YAML config.

> Very early-stage, not user ready.

## How it will work

1. **Templates** - every `.html` file inside `--templates` (including subdirectories) is a snippet / building block.
2. **Site config** - `--input` points to a YAML file that describes the site: title and metadata, navigation, and a list of pages whose entries can be marked to use a specific snippet as its template.
3. **Output** - snippets are copied as-is into `--output`, and the generator renders the index and navigation from the YAML config.

## Status

Template-directory validation and the recursive `.html` scan are implemented. The generator verifies that `--templates` and `--input` exist, scans the templates directory for `.html` files, and exits with a failure if anything is missing or nothing is found. The YAML config is not parsed yet.

Roadmap:

- [x] Coherent CLI: `--templates` for the snippet directory, `--input` for the YAML site config, `--output` for the destination, plus `--help` and `--version`
- [x] Recursively scan `--templates` for `.html` files, skipping unreadable directories
- [ ] Parse the `--input` YAML site config (site metadata, navigation, page list with snippet markers) via [glaze](https://github.com/stephenberry/glaze)
- [ ] Render the site: copy snippets as-is into `--output` and generate index + navigation from the config
- [ ] `--init`: generate default example snippets and `config.yaml`
- [ ] Ship a set of simple templates with releases, including some CSS
- [ ] Release CMake preset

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

Run `./s3g --help` for the full option list.
