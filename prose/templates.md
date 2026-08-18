## How snippets work

Every `.html` file inside the `--templates` directory is a snippet. The filename (without extension) becomes the snippet name. For example, `hero.html` defines a snippet called `hero`.

Subdirectories are scanned recursively, but snippet names must be unique; `foo/card.html` and `bar/card.html` both define a snippet called `card` and will collide. The scanner stops at a depth of 5 subdirectories, to stop early when a wrong path is passed (e.g. just ~ or /).

## Variable substitution

Use `{{name}}` to insert a value from the config. Values are substituted verbatim with no HTML escaping. If a value is not set, it collapses to empty text.

```html
<h1>{{title}}</h1>
<p>{{description}}</p>
```

## Conditionals

`{{#when key}}…{{/when}}` renders its body only when `key` has a non-empty value or a non-empty list. This avoids leaving empty tags for optional fields.

```html
{{#when author}}
<p>Written by {{author}}</p>
{{/when}}
```

## Loops

`{{#each key}}…{{/each}}` iterates over a list defined under `.lists` in the config. Each entry has a `data` map whose keys become `{{key}}` values inside the loop body. Entries also support an optional `name` field that becomes available as `{{name}}` inside the loop body.

```html
<ul>
  {{#each features}}<li>{{text}}</li>{{/each}}
</ul>
```

In the config:

```yaml
- snippet: featureList
  lists:
    features:
      - data:
          text: First feature
      - data:
          text: Second feature
```

## Child elements

`{{items}}` renders the child elements of the current entry. This is how you build composable layouts — a page element can contain nested elements that fill in `{{items}}` slots.

```yaml
- snippet: section
  title: Features
  items:
    - snippet: card
      title: Fast
      description: Written in C++23.
    - snippet: card
      title: Simple
      description: One YAML file.
```

## Navigation

`{{navbar}}` renders the site's navigation links from the `nav` section of the config. Each link uses the `link` snippet.

## Page-level values

- `{{siteTitle}}` is the site title from the top-level `title` field
- `{{title}}` is the current page's title

These are available in every page's `page` snippet.

## Prose loading

`{{prose}}` is populated from an external file when the element has a `from` field. The file format is detected from the extension:

- `.md` / `.markdown`, CommonMark markdown
- `.txt`, plain text (blank lines split paragraphs, double-space for line breaks)

```yaml
- snippet: proseContent
  from: my-article.md
```

Content is parsed into an AST and rendered to HTML. The rendered HTML is inserted verbatim in `{{prose}}`.

## Scope chain

Values are looked up through the scope chain. A nested element can reference a value set on a parent element or on the page itself. This means you don't need to repeat values; a child inherits from its parent.

## Escaping

Values are inserted verbatim. If your YAML contains `<`, `>`, or `&`, you are responsible for escaping them. A value that itself contains `{{` is inserted literally and not parsed as a placeholder.
