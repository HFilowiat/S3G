## How snippets work

Every `.html` file in your templates directory is a snippet. The filename (minus the extension) is the snippet name; so `hero.html` becomes `hero`.

Subdirectories work fine, but snippet names must be unique; `foo/card.html` and `bar/card.html` both become `card`, so watch out for name collisions. The scanner goes 5 levels deep (mostly to avoid accidentally scanning your whole home directory if you pass the wrong path).

## Variable substitution

Wrap a name in `{{braces}}` and it will pull the value from the config. No HTML escaping happens (see the escaping section below). Missing values become empty text.

```html
<h1>{{title}}</h1>
<p>{{description}}</p>
```

## Conditionals

`{{#when}}` is what I choose for optional fields, it only renders its contents when the value is non-empty. You can use it to avoid empty tags in your output, e.g:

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

## Child elements

`{{items}}` is where child elements go. This is how you are meant to compose layouts, a page element can contain nested elements that fill in the `{{items}}` slot.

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

The content gets parsed into an AST (abstract syntax tree) and rendered to HTML, which then gets pasted into `{{prose}}`.

## Scope chain

When S3g renders a template, it builds a scope chain (a stack of frames where each frame holds the values, lists, and children from one element.) The innermost frame (that is the current element) is on top.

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
        items:
          - snippet: card
            title: Fast
```

When rendering `{{title}}` in the `card` snippet the scope chain would behave as common sense dictates and never reach for the value of `title` in the `section` card, or the `Page` card. But the `card` in this example doesn't have `author`, so it falls all the way up to the `Page` `author`; "Alice".

You can override any parent value by defining it on a child element. The child's value has prority because it's checked first. This could be useful when using `{{#each}}` loops.

## Escaping

Values are inserted verbatim; if your YAML contains `<`, `>`, or `&`, you are responsible for escaping them. This behaviour was intended, but since then I have actually thought about it, and HTML escaping will be added at some point. A value that itself contains `{{` is inserted literally and not parsed as a placeholder.
