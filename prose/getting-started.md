## Requirements

- CMake 3.25 or newer
- A C++23 compiler (Clang 18+ or GCC 13+)
- Ninja

## Build from source

Clone the repository and build with CMake presets:

```bash
git clone https://codeberg.org/Fifrok/s3g.git
cd s3g
cmake --preset release
cmake --build --preset release
```

The binary will be at `build/release/s3g`.


## Create your first site

Create a directory structure like this:

```
my-site/
├── config.yaml
├── templates/
│   ├── page.html
│   └── hero.html
```

A minimal `config.yaml`:

```yaml
title: My Site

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

Two snippets are needed. `templates/page.html` is the outer wrapper and every page is rendered inside it:

```html
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <title>{{siteTitle}} - {{title}}</title>
</head>
<body>
  {{navbar}}
  <main>
    {{items}}
  </main>
</body>
</html>
```

`templates/hero.html` is the content snippet selected in the config:

```html
<section>
  <h1>{{title}}</h1>
</section>
```

## Required snippets

Some snippet names are reserved by the renderer:

- **`page`** is required. The outer wrapper for every page. Must contain `{{items}}` and `{{navbar}}`.
- **`navbar`** is required if `nav` has entries. Renders the navigation bar. Must contain `{{items}}`.
- **`link`** is required if `nav` has entries. Renders each navigation link with `{{text}}` and `{{href}}`.

## Build the site

```bash
s3g --templates ./templates --input config.yaml --output ./site
```

Open `site/index.html` in your browser.

To include CSS, images, or other static files, place them in `./static` (the default). They are copied verbatim into the output directory.

## CLI options

| Flag | Default | Description |
|------|---------|-------------|
| `--templates`, `-t` | `./templates` | Directory containing `.html` snippet files. |
| `--input`, `-i` | `./config.yaml` | Path to the YAML site config. |
| `--output`, `-o` | `./` | Output directory for rendered pages. |
| `--static`, `-s` | `./static` | Directory copied verbatim into output. |
| `--prose` | `./prose` | Directory containing prose content files (`.md`, `.txt`). |
