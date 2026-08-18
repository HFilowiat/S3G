S3G generates plain static HTML, any tool that serves or deploys static files will work.

Below is a list of tools that might be useful for working with any static website. 

## Local development

| Tool | Install | Command | Notes |
|------|---------|---------|-------|
| [Caddy](https://caddyserver.com/) | `brew install caddy` / packages | `caddy file-server -r site -l :8080` | Auto HTTPS, HTTP/2, zero config. |
| [Python](https://docs.python.org/3/library/http.server.html) | Already installed | `cd site && python3 -m http.server 8080` | Zero install fallback. |
| [live-server](https://www.npmjs.com/package/live-server) | `npm i -g live-server` | `live-server --port=8080 site` | Auto-refreshes browser on changes. |

## File watching

| Tool | Install | Notes |
|------|---------|-------|
| [watchexec](https://watchexec.github.io/) | `cargo install watchexec` / packages | Fast and cross-platform. |
| [entr](https://eradman.com/entrproject/) | packages | POSIX |
| [nodemon](https://nodemon.io/) | `npm i -g nodemon` | Primarily for Node but works with any command. |

## Deployment

| Target | Tool | Notes |
|--------|------|-------|
| [GitHub Pages](https://pages.github.com/) | GitHub Actions | Build S3G in CI, publish `site/`. |
| [Cloudflare Pages](https://pages.cloudflare.com/) | Wrangler / dashboard | Connect repo, set build command to cmake + s3g. |
| rsync | `rsync -avz site/ user@server:/var/www/` | Manual deploy to any SSH server. |
| [rclone](https://rclone.org/) | `rclone sync site remote:bucket` | S3, GCS, Backblaze B2, etc. |

## Production serving

| Tool | Notes |
|------|-------|
| [nginx](https://nginx.org/) | `root /var/www/site; try_files $uri $uri/ =404;` |
| [Caddy](https://caddyserver.com/) | `file_server { root /var/www/site }` |
| [Apache](https://httpd.apache.org/) | `.htaccess` with `mod_rewrite`, or just point DocumentRoot. |
| [Cloudflare CDN](https://www.cloudflare.com/cdn/) | Put any origin behind Cloudflare for caching + DDoS protection. |
