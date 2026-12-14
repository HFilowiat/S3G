## How snippets work

Every `.html` file in your templates directory is a snippet. The filename without its extension is the snippet name. `hero.html` becomes `hero`.

Subdirectories work, but snippet names must be unique. `foo/card.html` and `bar/card.html` both become `card`, and duplicate names abort the build. The scanner stops at 5 levels to avoid scanning a whole home directory when given the wrong path.

## Variable substitution

Wrap a name in `{{braces}}` and it pulls the value from the config or from the generator. Missing values become empty text.

```html
<h1>{{title}}</h1>
<p>{{description}}</p>
```

There is no expression language: `{{name}}` looks up a value by name, and `{{#when}}` / `{{#each}}` are the only block forms.

## Conditionals

`{{#when}}` renders its contents only when the value is truthy: any value except an empty string, `"false"`, or `"0"`. A non-empty list under the same name also counts as truthy. YAML booleans behave as expected: `banner: false` omits the block. Use it to avoid empty tags in output:

```html
{{#when author}}
<p>Written by {{author}}</p>
{{else}}
<p>Anonymous</p>
{{/when}}
```

Generated values that may be absent, such as `summary` and `author`, are only injected when they produce a non-empty value. That keeps these checks reliable.

A block may contain at most one `{{else}}`. `{{else if}}` is not supported. Nest another `{{#when}}` inside the else branch instead. Both branches are checked by the template soundness pass, even when only one renders for a particular page.

## Loops

`{{#each key}}…{{/each}}` iterates over a list. There are two sources of lists:

- lists declared under `lists` on an element
- lists the generator provides: `nav`, one list per collection, and the page's `tags`

Each entry's `data` map provides variables for a loop defined by the user. An entry can also have an optional `name` field.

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

`{{#each}}` also accepts an `{{else}}` branch, which renders when the list is missing or empty:

```html
{{#each features}}<li>{{text}}</li>{{else}}<li>No features yet.</li>{{/each}}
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

An unfilled slot renders nothing. A snippet can stay minimal and gain regions only when something fills them:

```html
<footer>
  <p>{{text}}</p>
  {{slot items}}
</footer>
```

Slots resolve on three tiers. Element slots belong to one element. Page shell slots live under a page's `slots` key and overwrite shared slots with the same name for that page. `slots` at the config top level are shared by every page. Use them when a region needs default content everywhere.

The name `body` is reserved for the generator and rejected in configs. It carries a page's elements, or a collection entry's body, into the selected layout. Navigation is a list named `nav`. `navbar` and `navLinks` are ordinary names. The tag prefix `slot ` is reserved too: a value named `slot` would collide with it.

## Layout selection

Standalone pages use the `page` snippet. Collection entries use their collection's `layout`, or the entry's own `layout` override. Every layout must resolve to a snippet. A missing one fails the build with the page path and snippet name.

## Navigation

Navigation is a generated list named `nav`. Render it with `{{#each nav}}`:

```html
<nav>
  {{#each nav}}<a href="{{url}}">{{text}}</a>{{/each}}
</nav>
```

Each item has `text`, `href`, and `url`. `href` is the raw config target. `url` resolves relative to the rendering page, which makes navigation work from nested pages. There is no `link` snippet or `navbar` / `navLinks` slot.

## Collection lists

Every collection is available as a list named after it on every page. For a collection called `posts`:

```html
{{#each posts}}
<article>
  <h2><a href="{{url}}">{{title}}</a></h2>
  <time datetime="{{dateIso}}">{{dateDisplay}}</time>
  {{#when summary}}<p>{{summary}}</p>{{/when}}
  {{#each tags}}<span>{{name}}</span>{{/each}}
</article>
{{/each}}
```

Item values are `url`, `path`, `title`, `slug`, `collection`, `date`, `dateIso`, `dateDisplay`, `description`, `summary`, `author`, and the item's own `tags` list. `url` resolves relative to the rendering page, which lets the same list work on `index.html` and on pages in subdirectories.

The page's tags are also available as a `tags` list:

```html
{{#each tags}}<span class="tag">{{name}}</span>{{/each}}
```

Tags carry `name`, `slug`, and `url`. `url` points to the generated taxonomy term page and is relative to the page doing the rendering.

## Page values

These are available in every page's layout:

- `{{siteName}}` is the site title from the config `title` field
- `{{title}}` is the page's title
- `{{date}}` and `{{dateIso}}` are the raw page date
- `{{dateDisplay}}` is the page date formatted with the site's `dateFormat`
- `{{description}}` is the page description
- `{{summary}}` is the page summary, or the description when no summary is set
- `{{author}}` is the page or entry author, falling back to the site author
- `{{language}}` is the site language
- `{{siteUrl}}` is the normalized site URL
- `{{rootPrefix}}` is the relative path from the page back to the output root, such as `""`, `"../"`, or `"../../"`. Use it for static assets
- `{{canonicalUrl}}` is the site URL joined with the page path
- `{{pageKind}}` is `standalone`, `collectionEntry`, `taxonomyTerm`, or `pagination`
- `{{slug}}` and `{{collection}}` are present on collection entries
- `{{jsonLd}}` and `{{openGraph}}` are present while those features are enabled

## Prose loading

`{{prose}}` is populated from an external file when the element has a `from` field. The file format is detected from the extension:

- `.md` / `.markdown`, CommonMark markdown parsed by [md4c](https://github.com/mity/md4c), with table and strikethrough extensions enabled

```yaml
- snippet: proseContent
  from: my-article.md
```

S3G parses the content into an AST (abstract syntax tree) and renders it to HTML for `{{prose}}`.

## Scope chain

S3G builds a scope chain for each template. Each frame holds values, lists, and slot children from one element. The innermost frame, the current element, sits on top.

`{{someValue}}` resolves from the current element up the stack. Child elements inherit ancestor values.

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

`{{title}}` in `card` resolves to the card's own `title`, `Fast`. It never reads the `section` or page `title`. `card` has no `author`, which makes `{{author}}` resolve to `Alice` on the page frame.

If a page key collides with a generator name, the generated name wins. `siteName` always wins. `jsonLd` and `openGraph` win while their features are enabled. The `summary` and `author` fallbacks are exceptions: an explicit standalone page value wins over the description or site author fallback.

Define a value on a child element to override its parent. The child's value wins because lookup checks it first. This helps inside `{{#each}}` loops.

## Escaping

Values from YAML and values injected by the generator are escaped for HTML before insertion. `{{prose}}`, `{{jsonLd}}`, and `{{openGraph}}` contain generated HTML and are inserted as-is. A value that itself contains `{{` is inserted literally and not parsed as a placeholder.
