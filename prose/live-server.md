S3G generates static HTML. If you wish to have a live preview, you may use a file watcher that rebuilds on changes and a local HTTP server.

# Potential solutions

## watchexec + Caddy

[watchexec](https://watchexec.github.io/) watches for file changes and runs a command. [Caddy](https://caddyserver.com/) serves files over HTTP.

Terminal 1: watch for changes and rebuild:

```bash
watchexec -w templates/ -w config.yaml -w prose/ -w static/ \
  -- s3g --templates ./templates --input config.yaml --output ./site --prose ./prose
```

Terminal 2: serve the output:

```bash
cd site && caddy file-server --listen :8080
```

Open `http://localhost:8080`. Every save triggers a rebuild and the browser refreshes.

## watchexec + Python

Terminal 1: watch for changes and rebuild:

```bash
watchexec -w templates/ -w config.yaml -w prose/ -w static/ \
  -- s3g --templates ./templates --input config.yaml --output ./site --prose ./prose
```


Terminal 2: serve the output:

```bash
cd site && python3 -m http.server 8080
```

Same watchexec command as above. Python's built-in server is good enough for local previews.

## entr

[entr](https://eradman.com/entrproject/) is a minimalist file watcher available on most BSDs and Linux:

```bash
ls templates/ config.yaml prose/ static/ | entr \
  s3g --templates ./templates --input config.yaml --output ./site --prose ./prose
```

Pair it with Caddy or Python for serving.

## Single command script

For easier use, you might want to combine the watcher and server into a shell script:

```bash
#!/bin/sh
watchexec -w templates/ -w config.yaml -w prose/ -w static/ \
  -- s3g --templates ./templates --input config.yaml --output ./site --prose ./prose &
WATCH_PID=$!

cd site && python3 -m http.server 8080

kill $WATCH_PID
```


