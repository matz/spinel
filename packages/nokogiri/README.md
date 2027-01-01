# nokogiri (bundled)

nokogiri 1.20.0, vendored as sqlite3-ruby is: the gem's Ruby (`nokogiri.rb`,
`nokogiri/`), its C extension (`ext/nokogiri`) and the gumbo HTML5 parser it
ships (`ext/gumbo`). `make` compiles the extension through the C extension
layer (docs/internals/cext-recorder.md) against the system libxml2 (2.13 or
later), libxslt and libexslt, where pkg-config finds them
(`LIBXML2_AVAILABLE`); elsewhere `require "nokogiri"` fails to load and the
package's tests are skipped.

```ruby
require "nokogiri"

doc = Nokogiri::HTML(html)
doc.css("a[rel~=nofollow]").each { |a| a["rel"] = "ugc" }
doc.at_css("title").text
doc.xpath("//meta[@property='og:image']/@content").text
puts doc.to_html
```

## What `require "nokogiri"` loads

The core: XML and HTML4 parsing (strings, with the errors of recovery and
the strict mode's SyntaxError), the tree (Node and its kinds, NodeSet,
Document, DocumentFragment), namespaces, XPath, CSS, editing and
serialization. Each part a program does not use still costs it compile time,
so the rest loads on its own require:

| require | for |
|---|---|
| `nokogiri/xml/builder`, `nokogiri/html4/builder` | `XML::Builder`, `HTML4::Builder`, `Nokogiri { ... }` |
| `nokogiri/xml/sax`, `nokogiri/html4/sax` | SAX parsers; `html4/sax` also for HTML4 parsing of an IO |
| `nokogiri/xml/reader` | `XML::Reader` |
| `nokogiri/xml/schema`, `nokogiri/xml/relax_ng` | validation |
| `nokogiri/xslt` | XSLT |
| `nokogiri/html5` | HTML5 (gumbo) |
| `nokogiri/decorators/slop` | `Nokogiri::Slop` |
| `nokogiri/encoding_handler` | `EncodingHandler` |
| `nokogiri/version` | `VersionInfo`, `VERSION_INFO` |
| `nokogiri/xml/xpath_handlers` | custom XPath functions (a handler passed to `xpath` / `css`) |

The gem has no `nokogiri/xml/xpath_handlers`: a program that runs under
both writes `require "nokogiri/xml/xpath_handlers" if RUBY_ENGINE == "spinel"`.
The file holds the stub of the send of a function's name to the handler,
which reaches every method of the program; a program that requires it takes
about twice as long to build.

## What differs from the gem

The gem's Ruby is changed where spinel cannot compile it, each change marked
`# spinel:` where it is made:

- the methods the gem defines by `class_eval` of a String (ParseOptions,
  SaveOptions, the CSS visitor's combinators) are written out;
- the platform's conditions (`jruby?`, `uses_libxml?`, `method_defined?`)
  are decided: the C extension, over libxml2;
- sends of a name made at run time call each method by name (`inspect`,
  `pretty_print`, `add_sibling`, the CSS nodes' `accept`), and
  `ClassResolver` finds a related class by names;
- not supported: decorators (`Document#slop!`, `Nokogiri::Slop`, a
  program's own), which `extend` each node and raise NotImplementedError;
  inside a builder block, a method of the block's self by a missing name
  (the name is an element's); `visit_function_*` / `visit_pseudo_class_*`
  hooks of an `XPathVisitor` subclass.

Two lines of the C are changed, marked `spinel:` in `ext/nokogiri/nokogiri.c`:
`LIBXML_LOADED_VERSION` and `LIBXSLT_LOADED_VERSION` are the headers'
versions, as the `COMPILED` ones are (the recorder runs Init at build time and
reads no shared library's data).

See the nokogiri row of docs/limitations.md.

## Tests

`test/*.rb` are checked against the gem itself (nokogiri 1.20.0 on CRuby
4.0, built against the same system libxml2:
`gem install nokogiri -- --use-system-libraries`): the core
(`nokogiri_core.rb`) and a custom XPath handler (`nokogiri_xpath_handler.rb`).
The parts loaded on their own require are not covered by tests yet.

## Updating

Replace `nokogiri/`, `nokogiri.rb` and `ext/nokogiri` from the gem (and
`ext/gumbo` from its `gumbo-parser/src`), then carry the `# spinel:`
changes over (`grep -rn "# spinel:" nokogiri nokogiri.rb`). `make`
regenerates the extension's declarations (`nokogiri/nokogiri.rb`,
`nokogiri/xml/xpath_handlers.rb`, both git-ignored).
