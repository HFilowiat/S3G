# S3G | Simple Static Site Generator

A minimal CLI static site generator written in C++23. It will read a YAML list of projects and render an HTML index from a set of template files.

> Very early-stage, not user ready.

## Status

Template-directory validation and `projects.yaml` parsing are implemented. The generator checks the input directory for `main.html`, `listItem.html` and `projects.yaml`, parses the project list via glaze, and exits with a failure if anything is missing or unreadable.

Roadmap:

- [x] Make the CLI complete and coherent: `--input` for the template directory, `--output` for the destination, plus `--help` and `--version`
- [x] Load and parse `projects.yaml` via [glaze](https://github.com/stephenberry/glaze)
- [ ] Render `index.html` from templates and the project list, writing the generated site to an output directory
- [ ] `--init`: generate default examples for `index.html`, `listItem.html` and `projects.yaml`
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

Place templates in `./template` and run the binary:

```bash
./build/debug/s3g
```

Run `./s3g --help` for the full option list.
