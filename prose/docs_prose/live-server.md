# Live server

S3G includes a development server:

```bash
s3g --serve
```

It builds the site, serves the output directory, and watches:

- `config.yaml`
- the templates directory
- the prose directory
- the static directory

Open `http://127.0.0.1:8080`. When a rebuild succeeds, the browser reloads
automatically.

## Options

```bash
s3g --serve --host 0.0.0.0 --port 9000
```

| Flag | Default | Meaning |
|---|---|---|
| `--host` | `127.0.0.1` | Address to bind |
| `--port` | `8080` | Port to bind |

## Audit while serving

`--serve` composes with the audit:

```bash
s3g --serve --doctor
s3g --serve --doctor --strict
```

- `--doctor` prints the full audit report after each rebuild.
- `--strict` blocks output updates when warnings appear.
- Errors and warnings are shown in a browser overlay.
- A failed or blocked build keeps serving the last good output.

The browser overlay reports link errors, metadata findings, template
soundness findings, orphan prose, and feed/sitemap problems.

## When to use an external server

The built-in server is intended for local development. For production, build
the site and serve the output with the same static hosting you use for any
other HTML site.
