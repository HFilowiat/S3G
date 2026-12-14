# Structured content as a build input

S3G treats `config.yaml` as the source of truth. Pages, collection entries,
taxonomies, and pagination are all declared or derived from that file.

That makes the site graph explicit: every output has a known origin, and every
relationship is available before rendering starts.
