If you wish to have a live preview, you may use a file watcher that rebuilds on changes and a local HTTP server. All of the bellow approaches have their own drawbacks, and are probably worse than a built-in `--serve` but that isn't in the scope of this project at the moment.

## Auto-reload

All of these solutions use [watchexec](https://watchexec.github.io/) as the file watcher for the site configuration files (`config.yaml`, `./templates`, `./static` and `./prose`), any other file watcher will work just as well. Any other HTTP servers will also work just as well as the ones listed, this is just a list of examples.

### browser-sync

[browser-sync](https://browsersync.io/) is a tool for "Keeping multiple browsers & devices in sync when building websites"

For our purpose it: watches the output files, serves the site, and auto-reloads the browser. I didn't reasearch any of the other features. 

Terminal 1: watch for changes in the site config and rebuild:

```bash
watchexec -w templates/ -w config.yaml -w prose/ -w static/ \
  -- s3g --templates ./templates --input config.yaml --output ./site --prose ./prose
```

Terminal 2: serve and auto-reload:

```bash
browser-sync start --server site --files "site/**"
```

Every save triggers a rebuild in terminal 1, and browser-sync detects the output change and auto-reloads the browser.

### live-server (Rust)

[live-server](https://crates.io/crates/live-server) is a tool for "Launching a local network server with live reload feature for static pages.".

Terminal 1: watch for changes in the site config and rebuild:

```bash
watchexec -w templates/ -w config.yaml -w prose/ -w static/ \
  -- s3g --templates ./templates --input config.yaml --output ./site --prose ./prose
```

Terminal 2: serve and auto-reload:

```bash
live-server site
```

Requires Rust (`cargo install live-server`). If you don't have Rust installed, browser-sync (uses `npm`) might be the easier option.

## Manual refresh

The approaches bellow rebuild on save but require manual browser refresh, on the other hand you might already have some of these tools installed. You can still have basic auto-reload with these, using some browser exensions, but it's a worse user experience then the above methods. Example extensions: 

- Chromium based: [Auto Refresh Page Reload](https://chromewebstore.google.com/detail/auto-refresh-page-reload/lkhdihmnnmnmpibnadlgjfmalbaoenem)
- Firefox: [Auto Refresh Plus](https://addons.mozilla.org/en-US/firefox/addon/auto-refresh-url/)

### Caddy

 [Caddy](https://caddyserver.com/) serves files over HTTP and much more. This is certinaly overkill for this purpose, but it works.

Terminal 1: watch for changes and rebuild:

```bash
watchexec -w templates/ -w config.yaml -w prose/ -w static/ \
  -- s3g --templates ./templates --input config.yaml --output ./site --prose ./prose
```

Terminal 2: serve the output:

```bash
cd site && caddy file-server --listen :8080
```

Open `http://localhost:8080`. Every save triggers a rebuild and the browser refreshes when the extension does it's job.

### Python

Python's built-in server is also a decent option.

Terminal 1: watch for changes and rebuild:

```bash
watchexec -w templates/ -w config.yaml -w prose/ -w static/ \
  -- s3g --templates ./templates --input config.yaml --output ./site --prose ./prose
```

Terminal 2: serve the output:

```bash
cd site && python3 -m http.server 8080
```

### entr

[entr](https://eradman.com/entrproject/) is a minimalist file watcher available on BSD, Linux and MacOs:

```bash
ls templates/ config.yaml prose/ static/ | entr \
  s3g --templates ./templates --input config.yaml --output ./site --prose ./prose
```

You can use it in place of [watchexec](https://watchexec.github.io/) in any example on this page.

## Shell script

For easier use, you might want to combine a file watcher and server into a shell script:

```bash
#!/bin/sh
watchexec -w templates/ -w config.yaml -w prose/ -w static/ \
  -- s3g --templates ./templates --input config.yaml --output ./site --prose ./prose &
WATCH_PID=$!
trap "kill $WATCH_PID" EXIT

browser-sync start --server site --files "site/**"
```
