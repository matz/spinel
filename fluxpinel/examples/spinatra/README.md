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
├── lib/spinatra.rb     the framework
├── blog.rb             2 apps: Blog, and Site on top of it
├── bin/blog.rb         the main: answers each request of a file
├── requests.txt        14 requests
└── gen.rb              writes many requests
```

## What the framework has

- Routes with `get`, `post`, `put` and `delete`, and parameters in the
  path (`/posts/:id`, `/admin/*`)
- `before` and `after` filters, for each path or for a pattern
- `halt`, `pass` and `redirect`
- `status`, `body`, `headers` and `content_type`
- `not_found`, and `error` for a class of exception
- A subclass of an app, which has the routes, the filters and the
  handlers of its parent too

The framework has no socket. `Blog.call(verb, path, query)` answers the
status, the headers and the body of one request.

## Differences from Sinatra

- `params` has String keys only. `params[:id]` is `nil`.
- A route answers a String, which is the body. An Integer or an Array
  is not a status.
- After `halt 404, "text"`, the body is the text. Sinatra runs the
  `not_found` block for each answer with the status 404.
- The framework does not decode the query (`%20`, `+`).
- `pass` works in a route only. After a `pass`, the parameters of the
  route stay in `params`.
- A filter with no path puts the path in `params["splat"]`.
- A path has 1 `*` at most. A parameter takes a whole part of the path,
  so `/f/:id.json` has no parameter `id`.
- `HEAD` does not use a `get` route. A `redirect` has the status 302
  for each verb.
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

## What comes next

Sinatra has parts that Spinel does not compile. The record of them is in
[docs/targets.md](../../docs/targets.md).
