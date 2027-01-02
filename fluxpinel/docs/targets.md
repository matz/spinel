# The targets

A target is a small real app that a user writes. The work makes one
target run, then the next. This page has the targets, the results, the
numbers and the causes of the open problems. Each set of numbers has
its date and its commit.

The targets now are logq (section 3) and Spinatra (section 6).

## 1. The measurement

`make measure` builds and runs each program of
`tools/measure_programs.tsv`. It tells if the output agrees with CRuby.
It also tells the time and the peak memory of the run, and the time of
the build.

`make measure` runs a program in these forms:

| Form       | What runs                                                      |
|------------|----------------------------------------------------------------|
| `cruby`    | CRuby                                                          |
| `interp`   | the interpreter alone                                          |
| `select`   | the binary of `xpin compile --select`                          |
| `classes`  | the binary of `xpin compile --select --ext-class LIST`         |
| `declared` | the binary of a build where the author names the native part   |

## 2. A script that prints a CSV file as a table

This script is not a target now, and `make measure` does not run it.
Most of its work is in the gems, and a target is an app that a user
writes. The section keeps the results of its dates.

- Source: `test/targets/csvtable/table.rb` (8 lines, 4 lines of
  input).
- Gems: terminal-table, unicode-display_width, unicode-emoji.

Results (2026-12-20, 563616f729):

| Form      | Output         | Run            | Build  | Binary  | What the interpreter runs |
|-----------|----------------|----------------|--------|---------|---------------------------|
| `cruby`   |                | 0.09 s, 16 MB  |        |         |                           |
| `interp`  | same as CRuby  | 0.07 s, 16 MB  |        |         | all of the app            |
| `select`  | same as CRuby  | 0.02 s, 16 MB  | 40 s   | 14.7 MB | all of the app            |
| `classes` | same as CRuby  | 0.02 s, 23 MB  | 66 s   | 20.6 MB | 4 places                  |

The input is too small to show a difference in speed.

The list of the `classes` form is
`Unicode::DisplayWidth,Unicode::Emoji`. The interpreter runs these 4
places:

- The unicode-emoji gem has 1 `autoload` with a path that it makes at
  run time.
- The unicode-display_width gem reads the constants of that file in 3
  places.

Open problem: in the `select` form, the interpreter runs all of the
app.

- Cause: a build with no list lets the interpreter call each public
  method of each class. Thus `spinel` compiles a method that the app
  does not call.
- `spinel` refuses one such method: `Style.defaults=` of the
  terminal-table gem (`lib/terminal-table/style.rb`, line 276).
- The build tells the classes to put in a list. A build with no list
  needs a change of the compiler.

## 3. logq

- Source: `examples/logq`. The app reads a log of 1 million lines.
  Then it runs a query script that it reads with `load`.
- The `errors` query selects and counts the rows with the methods of
  the library.
- The `per_row_block` query calls a block of the script for each row.

Results (2026-12-23, 1ffdcfe9b5):

| Query           | `cruby`         | `interp`         | `select`        | `declared`      |
|-----------------|-----------------|------------------|-----------------|-----------------|
| `errors`        | 2.61 s, 204 MB  | 10.19 s, 547 MB  | 1.44 s, 483 MB  | 1.43 s, 491 MB  |
| `per_row_block` | 2.48 s, 219 MB  | 7.22 s, 773 MB   | 4.50 s, 742 MB  | 4.68 s, 745 MB  |

Each form gives the same output as CRuby.

The `select` form needs no declaration of the author. Its build takes
38 s and gives 4 places to the interpreter:

- the `load` of the query script
- the 2 `define_method` calls of `Query#method_missing`
- the `send` of `Query#method_missing`, which asks the interpreter for
  a method that the interpreter defined

Open problem: the memory is 2 to 4 times that of CRuby. There are 2
causes.

The first cause is the garbage between two collections.

- After a collection, the next collection starts when the app has
  allocated as many bytes again as the bytes that stay in use.
- The app holds about 300 MB after the load. The `per_row_block` query
  makes one Hash for each row. Thus about 300 MB of garbage can stay.
- The environment variable `SPINEL_GC_HEADROOM_KB` sets a limit for
  such garbage. See [app_guide.md](app_guide.md), section 3.10.

The numbers below are from a program that loads the log and runs the
query with the block one time (2026-12-20, 8651ab0664):

| `SPINEL_GC_HEADROOM_KB` | A binary of Spinel alone | The interpreter alone |
|-------------------------|--------------------------|-----------------------|
| not set                 | 712 MB, 1.08 s           | 912 MB, 6.16 s        |
| 131072                  | 515 MB, 1.09 s           | 578 MB, 6.29 s        |
| 32768                   | 347 MB, 1.45 s           | 392 MB, 6.88 s        |

CRuby uses 233 MB for the same program.

The second cause is the size of the data that stays in use.

- After the load alone, the peak memory is 172 MB with CRuby, 434 MB
  with a binary of Spinel alone, and 535 MB with the interpreter alone.
- A binary of Spinel alone has no part of Fluxpinel. Thus most of the
  difference from CRuby comes from the runtime (`lib/`).
- An Array of the interpreter uses 16 bytes for each element. A typed
  Array of compiled code uses 8 bytes.

## 4. A script that converts Markdown to HTML

This script is not a target now, and `make measure` does not run it.
Most of its work is in the gems, and a target is an app that a user
writes. The section keeps the results of its dates.

- Source: `test/targets/kramdown/convert.rb` (7 lines, 48 lines of
  input).
- Gems: kramdown, rexml.

Results (2026-12-22, fc782a4d42):

| Form      | Output         | Run            | Build  | Binary  | What the interpreter runs |
|-----------|----------------|----------------|--------|---------|---------------------------|
| `cruby`   |                | 0.10 s, 19 MB  |        |         |                           |
| `interp`  | same as CRuby  | 0.10 s, 22 MB  |        |         | all of the app            |
| `select`  | same as CRuby  | 0.03 s, 23 MB  | 58 s   | 14.8 MB | all of the app            |

The input is too small to show a difference in speed.

Open problem: in the `select` form, the interpreter runs all of the
app. The build finds a place that it has no rule for, and then it
gives all of the app to the interpreter. These are the places, in the
order that the build finds them:

| Place                                                   | What the place has                            |
|---------------------------------------------------------|-----------------------------------------------|
| rexml, `lib/rexml/parsers/baseparser.rb`, line 13       | a `refine` in a branch for an old Ruby        |
| rexml, `lib/rexml/source.rb`, line 12                   | a `refine` in a branch for an old strscan     |
| kramdown, `lib/kramdown/converter/base.rb`, line 135    | `instance_eval { binding }`, for a template   |
| kramdown, `lib/kramdown/utils/configurable.rb`, line 34 | a `define_method` with a name of the run time |

- The build has a rule for one more place: the `require` of a path of
  the run time in `lib/kramdown/document.rb` (line 130). That place
  alone goes to the interpreter.
- The 2 branches with a `refine` do not run on a current Ruby. `spinel`
  refuses a `refine` that the source has, before the run.
- `spinel` refuses the calls of the methods that `configurable`
  defines (`lib/kramdown/converter/base.rb`, line 195).
- kramdown has more places of the same kind after these 4. The
  converter and the parser call a method by a name that they make from
  the type of an element (`send`). The document finds a class by its
  name (`const_get`), and `to_html` is a `method_missing`.

Thus the gem itself stays with the interpreter. An app with a heavy
part of its own needs a build that gives the gem to the interpreter and
compiles the rest. Such a build needs a call from the compiled part to
a method of a class of the interpreter, which is a change of the
runtime (`lib/`).

Open problem: with the rouge gem on the machine, a document with
syntax highlighting stops in the `interp` form and the `select` form.

- kramdown loads rouge when the machine has it. The script names no
  syntax highlighter, so its output is the same on each machine.
- Cause: `lib/rouge/lexers/apple_script.rb` (line 316) makes a regexp
  with more than 32 capture groups. The regexp engine of Spinel has a
  limit of 32 groups (`RE_MAX_CAPTURES`, `lib/regexp/re_internal.h`).

## 5. The tests of Spinel

`make regress` runs the tests of Spinel with the interpreter alone. The
list of the tests that give the same output as CRuby has 12,763 tests
(2026-12-17, d0fb732e8c).

`spinel` refuses 691 tests of Spinel. `xpin compile` makes each of them
a binary where the interpreter runs all of the app. For 521 of them,
the output of the binary is the same as CRuby (2026-12-17, d0fb732e8c).

## 6. Spinatra

- Source: `examples/spinatra`. It is a small web framework in the form
  of Sinatra, with apps in 2 styles.
- Each measured program of sections 6.1 and 6.2 answers 200,000
  requests from a file. It uses no socket.
- The libraries of those sections are the packages of Spinel.
  `lib/spinatra.rb` uses `uri`, and `lib/spinatra/erb.rb` uses `erb`.
  Section 6.4 has a server with a gem.

### 6.1 The modular style: all of the app is compiled

The app is a subclass of `Spinatra::Base` (`blog.rb`, the class
`Site`), and the main requires it (`bin/blog.rb`).

Results (2027-01-01, 3af8763cb6 with the list of 16 requests):

| Form     | Output         | Run             | Build  | What the interpreter runs |
|----------|----------------|-----------------|--------|---------------------------|
| `cruby`  |                | 3.91 s, 16 MB   |        |                           |
| `interp` | same as CRuby  | 30.22 s, 17 MB  |        | all of the app            |
| `select` | same as CRuby  | 1.48 s, 6 MB    | 7 s    | nothing                   |

`spinel` compiles all of the app of this step, so the binary of the
`select` form has no interpreter. The step has these parts of Sinatra:

- routes with parameters in the path
- `before` and `after` filters
- `halt`, `pass` and `redirect`
- `not_found`, and `error` for a class of exception
- a subclass of an app
- `helpers` with a block of defs
- the value of a block as the status, the headers and the body

Each block of the app runs with `instance_exec` on the object of the
request.

### 6.2 The classic style: the program loads the app at each run

The app is a file with `set`, `get` and the other words at the top
level (`site.rb`). The main loads it (`bin/serve.rb`), so a change of
the app needs no build. `lib/spinatra/main.rb` has `set` and `helpers`
in the way of Sinatra, and `lib/spinatra/erb.rb` has `erb`:

- `set` is a `define_method` on the singleton class of the app.
- `helpers` is an `include` of its modules in a class method. With a
  block, it is a `class_eval` of the block. `spinel` compiles that
  call, and the interpreter runs the block of the loaded app.
- `erb` is an `ERB.new(text).result(binding)` in a method of the app.

Results (2027-01-01, 3af8763cb6 with the list of 16 requests; 1
request of 16 has a template in a layout):

| Form     | Output         | Run             | Build  | What the interpreter runs |
|----------|----------------|-----------------|--------|---------------------------|
| `cruby`  |                | 7.32 s, 17 MB   |        |                           |
| `interp` | same as CRuby  | 37.60 s, 20 MB  |        | all of the app            |
| `select` | same as CRuby  | 5.89 s, 21 MB   | 131 s  | 4 places, and the app     |

- The 4 places are the `load` of the app, the call on
  `singleton_class` in `set`, the `include` in `helpers`, and the
  call of `result(binding)` in `erb`.
  - `spinel` has a singleton class as an object in its fundamental
    limits (`docs/limitations.md` of Spinel).
  - That document has no row for an `include` in a method body. The
    nearest row is `Klass.include(M)`, in the fundamental limits.
  - That document has `binding` as an object in its fundamental
    limits. The row of ERB in the same section has a template with
    Ruby code in a tag.
- The compiled part finds the route and runs the filters in their
  order. The interpreter runs each block of the app. A block reads a
  setting with `settings.title`, and calls a method of a helper.
- For a template, the compiled part reads the file and makes the Ruby
  source (`ERB#src` of the `erb` package). The interpreter runs the
  source, with the object of the request as self.
- The `select` form takes 80% of the time of CRuby, and about 1/6 of
  the time of the interpreter alone.

Limits that this step shows:

- The Hash of the headers, which the compiled part made, has String
  keys and String values. A block of the loaded app stores a pair of
  Strings with `headers["x-posts"] = "3"`. A value of another kind
  raises `TypeError`, where CRuby stores it.
- A loaded app with no `require "stringio"` of its own does not call
  `read` of a StringIO that the compiled part made. The call raises
  `NoMethodError` (2027-01-01, 3af8763cb6). With the `require`, the
  call works ([app_guide.md](app_guide.md), section 3.16). The
  `request.body` of the framework is an object of a class in Ruby,
  with `read` and `rewind`, so the app needs no `require`.
- The compiled part does not read a setting. See the side that calls,
  below.
- The compiled part does not see a method of `helpers`. A call there of
  a method that the app has too runs the method of the app, with no
  error.
- A block or a helper of the loaded app writes an instance variable
  that the framework names, such as `@status` and `@body`, with a value
  that fits the field ([app_guide.md](app_guide.md), section 3.14). A
  write of `@headers` raises `NotImplementedError`: the field is a
  Hash. A variable of the app alone works too: a helper with a memo
  (`@user ||= ...`) is an example.
- A file that the program loads has no app in the modular style. A
  class of that file under `Spinatra::Base` calls no method of
  `Spinatra::Base`: `new` and each word of the app raise
  `NotImplementedError`. The change is a candidate in
  [work_items.md](work_items.md), section 3.

The cost of the `uri` package. The framework calls 1 method of the
package, `URI.decode_www_form_component`. The numbers are from
2027-01-01, 2d52f23664, with a list of 15 requests (no `PUT`). The
framework of the column "No `uri`" has no
`require "uri"`, and decodes the query with a method of its own:

| Measure                                  | No `uri`  | With `uri` |
|------------------------------------------|-----------|------------|
| build of section 6.1                     | 2.5 s     | 6.4 s      |
| binary of section 6.1                    | 1.4 MB    | 2.0 MB     |
| run of section 6.1                       | 1.20 s    | 1.40 s     |
| build of the `select` form, this section | 59 s      | 130 s      |
| binary of the `select` form              | 22.3 MB   | 37.5 MB    |
| the same build with `--ext-class`        |           | 64 s       |
| the binary of that build                 |           | 22.9 MB    |

- The `select` form compiles each public method of each class, so
  that the interpreter can call it. That is the cause of most of the
  71 s and the 15 MB.
- `--ext-class Spinatra::Base,Spinatra::Application,Spinatra::Route`
  names the classes that the interpreter calls. The output and the
  time of the run stay the same. `xpin` does not find that list
  automatically.
- That list is correct for `site.rb`. A loaded app that calls a class
  out of the list gets an error
  ([app_guide.md](app_guide.md), section 3.8). An app that reads
  `request` needs `Spinatra::Request` and `Spinatra::Body` in the list.
- The run of section 6.1 is slower for requests with no query too
  (1.03 s to 1.19 s for 173,334 requests). So the decode is not the
  main cause. The cause is open.

### 6.3 The parts of Sinatra that Spinel does not compile

Open problem: the parts of Sinatra that define a method when the app
starts. The table has the way of Sinatra 4.2.2 (`lib/sinatra/base.rb`)
for each part, and what `spinel` refuses in a program of 10 to 20
lines with that way (2026-12-23, df1fcd1db0). The output of each
program is the same as CRuby.

The last column has the kind of the limit in `docs/limitations.md` of
Spinel, with the line of the document (2026-12-23). A fundamental
limit is one that Spinel keeps.

| Part of Sinatra          | The way of Sinatra                                                | What `spinel` refuses                         | Kind of the limit      |
|--------------------------|-------------------------------------------------------------------|-----------------------------------------------|------------------------|
| `set :title, "Blog"`     | `singleton_class.class_eval { define_method(option) { value } }`  | `singleton_class`                             | fundamental (line 114) |
| `set :port, 4567`        | `singleton_class.class_eval("def #{name}() #{content}; end")`     | `singleton_class`, ahead of the String        | fundamental (line 114) |
| the block of a route     | `define_method`, `instance_method`, `remove_method`, `bind`       | a `define_method` with a name of the run time | fundamental (line 60)  |
| the DSL of the top level | `define_method` in a loop, with a `send` to the app, and `extend` | a `define_method` with a name of the run time | fundamental (line 60)  |
| `helpers do ... end`     | `class_eval(&block)`                                              | nothing, for a block of defs (see below)      |                        |
| `register do ... end`    | `Module.new(&block)` and `extend`                                 | `extend` on an object                         | fundamental (line 96)  |
| `Sinatra.new { ... }`    | `Class.new(base)` and `class_eval(&block)`                        | `Class.new` with a superclass in a variable   | fundamental (line 68)  |
| `erb :index`             | Tilt runs the template with the object of the request as self     | not probed                                    |                        |

- The `select` form has a rule for the 2 rows of `set` (section 6.2).
  For each other row that `spinel` refuses, it has no rule, and the
  interpreter runs all of the program.
- `helpers` with modules (`helpers Format`) is not in the table. Its
  way in Sinatra is `include(*extensions)` in a class method. `spinel`
  refuses that call, and the `select` form has a rule for it
  (section 6.2).
- The row of `helpers do ... end` is for a block in the compiled part:
  an app in the modular style. `spinel` compiles the block that comes
  through `helpers` when the call is in a class body (5b0d083b3a). The
  example has that form (section 6.1). `docs/limitations.md` of Spinel
  has the forms that `spinel` refuses. Examples:
  - a block that reads a local variable around it
  - a block with `attr_reader`, `include`, `define_method` or a
    constant
  - a call of `helpers` in a method or in a block
- The program of that app loads `lib/spinatra.rb` and not
  `lib/spinatra/main.rb`. With `lib/spinatra/main.rb`, `spinel`
  refuses the block of an app in the modular style.
- A `def` in a `proc`, in a lambda or in a block that a method stores
  makes `spinel` refuse the `class_eval` in `helpers`, also in a
  program that does not call `helpers`. The interpreter then runs all
  of that program.
- An Integer, a Symbol, `true`, `false` or `nil` as the value of `set`
  takes the way with a String. Each other value takes the way with
  `define_method`.
- The probes of the DSL of the top level and of `Sinatra.new` have a
  second refusal: the call of `get` on the next lines.
- The `erb` row has no probe of the way of Tilt. A probe of ERB of the
  standard library (`ERB.new(src).result(binding)` in a method of the
  object) stops at `binding`.

The first part is `set`. It has 2 sides:

- The side that defines works. The rule of `singleton_class` gives the
  statement to the interpreter, and the interpreter gives the class
  method to the compiled class.
- The side that calls works in code that the interpreter runs
  (section 6.2). In the compiled part, it needs a change of the
  compiler or the runtime. A compiled `settings.port` calls a method
  that the interpreter alone has. `spinel` refuses 1 of 5 forms of
  such a call at build time (`self.class.port` in an instance method).
  It compiles the other 4 forms, and no rule of the `select` form sees
  them. A call of a name that no class has raises `NoMethodError`
  where it runs, by the design of Spinel (`docs/limitations.md`,
  line 1258).

### 6.4 A server with WEBrick

`lib/spinatra/webrick.rb` gives the requests of a WEBrick server to an
app, and `bin/blog_server.rb` is the server of the app of section 6.1.
WEBrick is the gem (1.9.2). Spinel has no package for it. The adapter
is a servlet with its own `service`, so each verb reaches the app.

Results with the gem as it is (2027-01-01, 95ba78505b):

- `spinel --defer-refusals -I WEBRICK_LIB` compiles the app, the
  framework and the gem. The build takes 41 s, and the binary has
  8.9 MB and no interpreter.
- `spinel` refuses 1 place of the gem: the `Module.new.module_eval` of
  `webrick/httpservlet/erbhandler.rb`, line 80. The server does not run
  that place.
- The answers to 9 kinds of requests are the same as with CRuby. The
  interpreter alone gives the same answers.

The `select` form with a server of the classic style (2027-01-02,
adfc8fe584). The main file loads the app of section 6.2 with
`load ARGV[0]`, and starts a WEBrick server for `Spinatra::Application`.
The repository does not have this main file. The gem is a copy with
one change: the body of `evaluate` in
`webrick/httpservlet/erbhandler.rb` is a `raise`. The directory of the
gems has no bcrypt gem. WEBrick names bcrypt in a method, and `xpin`
adds each installed gem that the program names.

- `xpin compile --select` gives 8 places and the app to the
  interpreter. `spinel` compiles the rest of the main file, of the
  framework and of the gem. The places are:
  - the `load` of the main file
  - 3 places of the framework: the template of the ERB, a
    `singleton_class` and an `include`
  - 4 reads of constants that no compiled file defines
    (`BCrypt::Password` and `Process::Sys`, 2 reads each)
- The build takes 578 s. The binary has 90 MB, and 25 MB with no debug
  information.
- The answers to 9 requests are the same as with CRuby: 2 `GET`, 2
  `GET` of a page with a template, a `PUT` and a `POST` with a body,
  and 3 requests with no route (one is a `DELETE`).
- The server holds 30 MB after 7 of those requests.

Open problem: the `select` form with the gem as it is (2027-01-02,
adfc8fe584). The interpreter runs all of the program, for the server
of section 6.1 and for a server of the classic style. The method
`evaluate` of `erbhandler.rb` has 2 places with no rule:

- `Module.new.module_eval` with a block, line 80. `spinel` refuses the
  form in a method (matz/spinel#22024).
- `erb.result(binding)`, line 83. The rule for an ERB with a `binding`
  takes `ERB.new(...).result(binding)` in one expression, and this ERB
  is a parameter.

`xpin` names the first place only. The second one shows with the
module of line 80 in a local.

Note: the `select` form has no way to move a refusal to the run, as
`--defer-refusals` of `spinel` does.
