# Deterministic output

Builds are ordered and reproducible. S3G avoids build timestamps in generated
content and uses stable sorting for collections, feeds, and sitemaps.

The output manifest records exactly what the last build generated, so stale
files can be removed without touching unrelated files.
