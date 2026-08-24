## How snippets work

Every `.html` file in your templates directory is a snippet. The filename (minus the extension) is the snippet name; so `hero.html` becomes `hero`.

Subdirectories work fine, but snippet names must be unique; `foo/card.html` and `bar/card.html` both become `card`, and duplicate names abort the build. The scanner goes 5 levels deep (mostly to avoid accidentally scanning your whole home directory if you pass the wrong path).

## Variable substitution

Wrap a name in `{{braces}}` and it will pull the value from the config. No HTML escaping happens (see the escaping section below). Missing values become empty text.

```html
<h1>{{title}}</h1>
<p>{{description}}</p>
```

## Conditionals

`{{#when}}` is what I choose for optional fields, it only renders its contents when the value is true-ish (anything except an empty string, `"false"`, or `"0"`). A non-empty list defined under the same name counts as true-ish too. So YAML booleans behave the way you'd expect: `banner: false` keeps the block out of your output. You can use it to avoid empty tags in your output, e.g:

```html
{{#when author}}
<p>Written by {{author}}</p>
{{/when}}
```

## Loops

`{{#each key}}…{{/each}}` iterates over a list defined under `.lists` in the config. Each entry's `data` map provides the variables for the loop. There's also an optional `name` field.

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

## Slots

`{{slot name}}` marks a named structural slot. This is how you compose layouts: an element can fill another element's slots, and the page shell itself is built from slots too.

In the config, a `slots` mapping groups nested elements under slot names:

```yaml
- snippet: section
  title: Features
  slots:
    items:
      - snippet: card
        title: Fast
        description: Written in C++23.
      - snippet: card
        title: Simple
        description: One YAML file.
```

The matching snippet renders each filled slot where its marker stands:

```html
<section>
  <h2>{{title}}</h2>
  {{slot items}}
</section>
```

An unfilled slot renders nothing, so a snippet can stay minimal and gain regions only when something fills them:

```html
<footer>
  <p>{{text}}</p>
  {{slot items}}
</footer>
```

Slots resolve on three tiers. Element slots belong to one element. Page-shell slots live under a page's `slots` key and overwrite same-named shared slots for that page. Top-level `slots` in the config are shared by every page; use them when a region needs default content everywhere.

The names `body`, `navbar` and `navLinks` are reserved and rejected in configs: the generator fills them itself. `body` carries a page's elements into `page.html`, `navbar` places the navigation bar, and `navLinks` receives the individual links inside it. The tag prefix `slot ` is reserved too: a value named `slot` would collide with it.

## Navigation

Navigation is wired through the reserved slots. `page.html` places `{{slot navbar}}`, the generator fills it with the `navbar` snippet, and `navbar.html` places `{{slot navLinks}}` to receive one `link` snippet per entry in the config's `nav` section.

## Page-level values

- `{{siteTitle}}` is the site title from the top-level `title` field
- `{{title}}` is the current page's title

These are available in every page's `page` snippet.

## Prose loading

`{{prose}}` is populated from an external file when the element has a `from` field. The file format is detected from the extension:

- `.md` / `.markdown`, CommonMark markdown parsed by [md4c](https://github.com/mity/md4c), with table and strikethrough extensions enabled
- `.txt`, plain text (blank lines split paragraphs, double-space for line breaks)

```yaml
- snippet: proseContent
  from: my-article.md
```

The content gets parsed into an AST (abstract syntax tree) and rendered to HTML, which then gets pasted into `{{prose}}`.

## Scope chain

When S3G renders a template, it builds a scope chain (a stack of frames where each frame holds the values, lists, and slot children from one element.) The innermost frame (that is the current element) is on top.

When you use `{{someValue}}`, it's looked up starting from the current element and going up the stack until it finds it. This means a child element inherits all values from its ancestors. 

### Example

```yaml
pages:
  - path: index.html
    title: Home
    author: Alice
    elements:
      - snippet: section
        title: Features
        slots:
          items:
            - snippet: card
              title: Fast
```

When rendering `{{title}}` in the `card` snippet the scope chain would behave as common sense dictates and never reach for the value of `title` in the `section` card, or the `Page` card. But the `card` in this example doesn't have `author`, so it falls all the way up to the `Page` `author`; "Alice".

If a page key collides with a name the generator fills itself, the generated name is the one kept. `siteTitle` is always replaced, and `jsonLd`, `openGraph` are replaced whenever their features are enabled.

You can override any parent value by defining it on a child element. The child's value has priority because it's checked first. This could be useful when using `{{#each}}` loops.

## Escaping

Values are inserted verbatim; if your YAML contains `<`, `>`, or `&`, you are responsible for escaping them. This behaviour was intended, but since then I have actually thought about it, and HTML escaping will be added at some point. A value that itself contains `{{` is inserted literally and not parsed as a placeholder.
