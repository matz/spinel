# Spinatra

Spinatra is a small web framework in the form of Sinatra. It is a target
of Fluxpinel: an app that a user writes, with a part that must be fast
and a part that the program defines when it runs.

- The fast part answers a request. It finds the route, runs the filters
  and runs the block of the route.
- The dynamic part defines the app. Sinatra defines methods at the start
  of the app for `set`, `helpers`, `register` and the DSL of the top
  level.

Each file is plain Ruby. No file uses an API of Fluxpinel, and CRuby runs
the same files.

## Files

```
examples/spinatra/
├── lib/spinatra.rb          the framework
├── lib/spinatra/main.rb     the classic style: `set`, `helpers`, the top level
├── lib/spinatra/erb.rb      the `erb` helper
├── lib/spinatra/webrick.rb  a WEBrick server for an app
├── blog.rb                  the modular style: 2 apps, Blog and Site
├── bin/blog.rb              its main: answers each request of a file
├── bin/blog_server.rb       its server: answers HTTP requests
├── site.rb                  the classic style: an app at the top level
├── views/                   its templates: `page.erb` and `layout.erb`
├── bin/serve.rb             its main: loads the app at each run
├── requests.txt             16 requests
└── gen.rb                   writes many requests
```

## What the framework has

- Routes with `get`, `post`, `put` and `delete`, and parameters in the
  path (`/posts/:id`, `/admin/*`)
- `before` and `after` filters, for each path or for a pattern
- `halt`, `pass` and `redirect`
- `status`, `body`, `headers` and `content_type`
- The value of the block of a route, of `not_found` or of `error` as
  the answer: a String is the body, an Integer is the status, and an
  Array is the status, the headers (not mandatory) and the body
  (`[202, { "x-post" => "2" }, "kept"]`). `[404]` is the status alone,
  and an Array with no status is the body. `halt` takes the same
  forms as its arguments, also in a filter
  (`halt 403, { "x-a" => "1" }, "no"`).
- `request`, with `request_method`, `path_info`, `query_string`,
  `content_type` and `body`
- `not_found`, and `error` for a class of exception
- A subclass of an app, which has the routes, the filters and the
  handlers of its parent too
- `helpers` with a block
- `erb`, with a layout and with locals (`lib/spinatra/erb.rb`)

The framework has no socket. `Blog.call(verb, path, query)` answers the
status, the headers and the body of one request. The call takes the
body and the content type of the request as 2 more arguments.
`lib/spinatra/webrick.rb` gives the requests of a WEBrick server to
that call.

## Differences from Sinatra

- `params` is a Hash with String keys. `params[:id]` reads
  `params["id"]`. `params.key?(:id)` is `false`, and
  `params.fetch(:id)` raises `KeyError`. Write with a String key:
  `params["title"] = "x"`.
- A value of a block that is not a String, an Integer, an Array or
  `nil` is the body, through `to_s`. Sinatra takes such a value as the
  body only when it has `each`.
- After `halt 404, "text"` or a value with the status 404, the body is
  the text. Sinatra runs the `not_found` block for each answer with
  the status 404.
- `halt` with no argument keeps the body that the app has set. Sinatra
  gives an empty body.
- The framework decodes the query and a form body with
  `URI.decode_www_form_component` of the `uri` package. For a key or a
  value with a `%` and no 2 hex digits after it, the answer has the
  status 400, and no filter and no route runs.
- The pairs of a body go in `params` only for the content type
  `application/x-www-form-urlencoded`. A body with no content type is
  not a form. The framework does not read a multipart body.
- `request.body` has `read` and `rewind` only. `request` has no `env`
  and no cookies. `request.content_type` is `""` for a request with no
  content type.
- The framework does not decode the path.
- `pass` works in a route only. After a `pass`, the parameters of the
  route stay in `params`.
- A filter with no path puts the path in `params["splat"]`.
- A path has 1 `*` at most. A parameter takes a whole part of the path,
  so `/f/:id.json` has no parameter `id`.
- `HEAD` does not use a `get` route. A `redirect` has the status 302
  for each verb.
- `not_found` in a route ends it with the status 404 and the body that
  the route has set. It does not run the `not_found` block.
- In the classic style, the words of the top level (`get`, `set`,
  `before`) reach the app from a route too. Sinatra gives them to the
  top level only.
- `set` takes 1 name and 1 value. A Proc as the value is the value, and
  `set` makes no `title=`. `enable` and `disable` take 1 name.
- `helpers` takes a block. In the classic style, it takes modules too.
  `spinel` refuses some forms of the block in the modular style, such
  as one that reads a local variable around it (`docs/targets.md`,
  section 6.3).
- `erb` takes the name of a template, `locals:` and `layout:`. The
  value of `layout:` is `true` or `false`, and the layout is
  `layout.erb`. The keys of `locals:` are Symbols.
- A layout has the text of the template at `<%= yield %>`, as in
  Sinatra.
- One directory has the templates of each app:
  `Spinatra::Base.views = "dir"`. `set :views` does not name it.
- `error` needs a class of exception.
- An exception with no `error` block leaves the framework, and the
  `after` filters do not run. An exception of an `after` filter goes to
  its `error` block, also after another `error` block.

## Run

From `fluxpinel/`:

```sh
ruby examples/spinatra/bin/blog.rb examples/spinatra/requests.txt
build/fluxpinel examples/spinatra/bin/blog.rb examples/spinatra/requests.txt
../bin/spinel examples/spinatra/bin/blog.rb -o /tmp/blog
/tmp/blog examples/spinatra/requests.txt
```

The 3 commands print the same lines. Spinel compiles all of the app, so
the binary has no interpreter.

## A server with WEBrick

`bin/blog_server.rb` answers HTTP requests with the app of `blog.rb`.
It needs the WEBrick gem (`gem install webrick`). From `fluxpinel/`:

```sh
WEBRICK_LIB=$(ruby -e 'print Gem::Specification.find_by_name("webrick").full_gem_path + "/lib"')
../bin/spinel --defer-refusals -I "$WEBRICK_LIB" \
  examples/spinatra/bin/blog_server.rb -o /tmp/blog_server
PORT=9292 /tmp/blog_server
```

In another terminal:

```sh
curl http://127.0.0.1:9292/posts/2
# post 2: Spinel
curl -H 'content-type: application/json' -d '{"rate":"100%"}' http://127.0.0.1:9292/notes
# a note of 15 bytes (application/json)
```

Spinel compiles the app, the framework and the source of the gem. The
binary has no interpreter. `spinel` refuses 1 place of WEBrick, which the
server of this example does not run, and `--defer-refusals` moves that
refusal to the run. CRuby runs the same file:
`ruby examples/spinatra/bin/blog_server.rb`.

The server listens on 127.0.0.1 only. The app gets the query of the
URL in `params`. The pairs of a form in the body go in `params` too
(`title=Nine`). A route reads a body of another content type with
`request.body.read`.

## The classic style

`site.rb` is an app at the top level of a file, with settings and with
helpers:

```ruby
set :title, "My Blog"
enable :footer

module Format
  def counted(text) = "#{text} (#{POSTS.size} in all)"
end

helpers Format

helpers do
  def shout(text) = text.upcase
end

get("/") { counted("welcome to #{settings.title}") }
```

`bin/serve.rb` loads the app at each run, so a change of the app needs
no build:

```sh
ruby examples/spinatra/bin/serve.rb examples/spinatra/site.rb examples/spinatra/requests.txt
build/xpin compile --select examples/spinatra/bin/serve.rb -o /tmp/serve
/tmp/serve examples/spinatra/site.rb examples/spinatra/requests.txt
```

The build gives 4 places to the interpreter:

- the `load` of the app
- the call on `singleton_class` in `set`
- the `include` in `helpers`
- the call of `ERB.new(...).result(binding)` in `erb`, which runs the
  template and then the layout

Spinel compiles the framework. The interpreter runs the app, and it
alone has the methods of the settings and of the helpers.

A route gives its body with a template:

```ruby
get("/pages/:id") do
  @id = params["id"]
  erb :page, locals: { title: "Hello", tags: %w[ruby spinel] }
end
```

The compiled part reads the file of the template and makes its Ruby
source. The interpreter runs that source with the object of the request
as self. The template thus reads `@id`, a setting and a helper, as a
block of the app does.

- Read a setting in the app only. The compiled part does not find
  `settings.title`.
- Call a method of a helper in the app only. The compiled part does not
  see the module.
- The app writes `@status` and `@body` of the framework
  (`@status = 404`). A write of `@headers` stores a copy of the Hash,
  so change `@headers` itself after it. A variable of the app alone
  works too, such as the memo of a helper:
  `def user = @user ||= find_user`.
- Give a String as the value of a header: `headers["x-posts"] = "3"`.
  The Hash of the headers is one of the compiled part, with String keys
  and String values. `headers "x-posts" => 3` takes each kind of value.

## What comes next

Sinatra has parts that Spinel does not compile. The record of them is in
[docs/targets.md](../../docs/targets.md).
