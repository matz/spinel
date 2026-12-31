# The `json` package: design notes

This explains how spinel implements Ruby's `json`, why it is built this way,
and where to change it. Read this before you add a JSON option or touch
`sp_json.c`, or before you special-case JSON in the compiler.

## Goal

The goal is the public API of ruby/json 2.18, unchanged wherever spinel can
compile it:

- `JSON.parse`, `generate`, `pretty_generate`, `dump` and `load`;
- `JSON::State`, `JSON::Parser`, `JSON::Coder` and `JSON::GenericObject`;
- `#to_json(state)` and `json_create`;
- the parser options `object_class`, `array_class`, `create_additions`,
  `on_load` and `decimal_class`.

Private helpers are free to differ from the gem.

## Shape: a C core under a Ruby API

```
            public API (Ruby, json.rb)        <- what programs call
   JSON.parse / generate / dump / load, State, Parser, Coder, GenericObject
              |                         |
     options read at runtime    on_load, object_class, json_create,
     (a real Hash, not compile- to_json(state) as ordinary Ruby calls
      time special cases)               |
              v                         v
            C core (sp_json.c)            <- hot loops only
   tokenize/parse to plain values, escape strings, format floats,
   generate a tree of plain values with fixed options
```

- **C does the byte work.** Scanning, unescaping, number parsing, escaping
  and float formatting stay in C. They are hot, and they don't depend on
  user code.
- **Ruby does everything that touches user code or user options.** A `State`
  is a real object; `obj.to_json(state)` is a normal method call; and the
  options Hash is read when the program runs. The compiler sees ordinary Ruby
  and types it like any other package code.
- **The fast path is unchanged.** `JSON.parse(str)` and `JSON.generate(obj)`
  with no options and no user hooks go straight to C, as before.

## Why not the alternatives

Spinel compiles the whole program ahead of time, so there is no `eval`, no
runtime method definition and no `Object#extend`. Several designs were
weighed.

| approach | what it is | why not (alone) |
|---|---|---|
| A. compiler special cases | each option recognised in codegen and lowered to a C call | the earlier design: `State`, `Coder` and `Parser` can't be objects, and every option is compiler work |
| B. reflection tables | the compiler emits per-class metadata, as Go's `reflect` reads type info baked into the binary | needed only for what spinel can't already do (see below) |
| C. pure-Ruby port | the gem's Ruby generator plus a Ruby parser | parse results are loosely typed values throughout, which is slow, and so is the per-byte work in Ruby |
| D. hybrid (chosen) | C core plus a Ruby API, as above | |
| E. typed decode | per-class decoders the compiler generates (Go structs, Crystal `JSON::Serializable`, serde) | an API addition, not parity. It may come later as an opt-in |

### The "bit of B": lookups by name come from whole-program compilation

The parts of ruby/json that look most dynamic are runtime lookups:

- `create_additions` reads `"json_class": "Foo"` and calls
  `Object.const_get("Foo").json_create(h)`;
- `object_class: Foo` calls `Foo.new` and `obj[k] = v`.

A Go program needs reflection for this. Spinel already sees every class the
program defines, so `Object.const_get(runtime_string)`, a class held in a
variable, and `respond_to?(:json_create)` all compile to lookups over the
known classes. The package uses these plain Ruby calls. A name that isn't
among the program's classes raises `NameError`, exactly as in CRuby. That
is also the safe answer, since data can't name a class the program doesn't
contain.

## How parsing works

`JSON.parse(src, opts)` → `JSON::Parser.new(src, opts).parse`.

A call with no options, or with literal option keys that only set the C
parser's flags (below), goes to `JSON.__parse_core` instead
(`desugar_json_parse_core`), whose answer is the C core's tree alone. Its
values are then typed as JSON's core values, where `JSON.parse`'s own answer
may be any class the Loader makes (`object_class`, `create_additions`).

1. The options Hash is read in Ruby, using `ParserOptions.prepare`, which
   is the gem's own code. As in the gem, `object_class`, `array_class` and
   `create_additions` all become a single `on_load` callback.
2. The C parser takes only flags it can act on by itself:
   `max_nesting`, `allow_nan`, `allow_trailing_comma`,
   `allow_control_characters`, `allow_duplicate_key` and `symbolize_names`.
   It returns plain Ruby values. (`freeze` is a step of the Loader below:
   each Hash and Array frozen and each String interned as it is completed,
   ahead of `on_load`, as the gem's parser builds them.)
3. If there is an `on_load`, Ruby walks the result innermost-first and replaces
   each value with `on_load.call(value)`. The gem's C parser calls `on_load`
   in the same order, as each value is completed, so the results match:
   children before their container, and each object key ahead of its value.

## How generating works

`JSON.generate(obj, opts)` → `JSON::State.generate(obj, opts)`.

- **No options: C.** `JSON.generate(obj)`, `JSON.dump` and a bare
  `x.to_json` run the C walk (`sp_json_val`). (`JSON.pretty_generate` always
  takes the State walk below, which lays out a program's own `#to_json` as
  json does.) When it meets an object with its own `#to_json`, it
  calls back into the program through the hook the compiler emits
  (`sp_obj_to_json_fn`). The hook passes the method a `JSON::State` made
  for each walk, at the value's depth, as json's generate passes its State.
  The walk stores the State in its own buffer, on its own stack, so a nested
  walk and another Thread's walk each have their own.
  A `JSON.generate(x)` call goes to `JSON.__generate` directly
  (`desugar_json_generate_core`), so a program that never makes a State
  carries none of its code. A program with a `#to_json` of its own, or its own
  `JSON.generate`, keeps the call as written: the hook needs a State to pass.
- **Options or a State: Ruby.** `JSON::State#generate` walks the value in
  Ruby (`State#__emit`):
  - core values are handled in place;
  - a program object gets `obj.to_json(self)`, just as json calls it, through
    the generated hook (`JSON.__user_call`) where the hook has an arm for its
    class, so an answer that is not a String raises TypeError;
  - anything else is `obj.to_s` as a JSON string.

  C still writes every String (`sp_json_escape`, which does ascii_only,
  script_safe and the UTF-8 check) and every Float (`sp_json_float_text`).
  The layout rules (indent, space, space_before, object_nl, array_nl) and
  the depth check copy json's C generator (`generate_json_object` and
  `generate_json_array` in `ext/json/ext/generator/generator.c`), not
  its pure-Ruby generator, which differs in small ways.

### `x.to_json(state)` and the one compiler pass

The idiom a program writes is:

```ruby
def to_json(*a) = { "x" => @x }.to_json(*a)
```

The inner call is a core value's `#to_json` given the State. json
continues the walk from that State's depth, so the nested object comes
out indented inside a `pretty_generate`. In spinel, a core value's
`to_json` is a compiler builtin, so the compiler can't route it to a Ruby
method of the package by itself. One desugar pass does it instead
(`desugar_json_state_to_json` in `src/analyze_desugar.c`):

```
x.to_json(arg)     ->   JSON.__to_json_call(x, own, arg)   (json required, one argument or a splat)
```

For a core value, `JSON.__to_json_call` builds a State from the argument
(`State.from_state`) and continues the walk; a program object's own
`#to_json` gets the arguments as the call gave them. `own` lists the core
classes the program reopens with a `#to_json` of its own (`class Integer;
def to_json(*)`), whose values call it, as CRuby dispatches. The pass skips
`packages/json/json.rb` itself, where `obj.to_json(self)` must stay the real
call to the program's own method. `x.to_json` with no argument, and
`x&.to_json(st)` (whose argument is not evaluated on nil), are not rewritten
and keep the C path.

## json/add

The gem's `lib/json/add/*.rb` files are copied into `json/add/` as they are.
Where spinel can't compile a line as written, the line is changed and marked
`# spinel:`:

- **range, regexp:** `Range.new(...)` / `Regexp.new(...)` are named
  explicitly, because a bare `new` (or a splat into a core class's `new`)
  inside a reopened core class isn't reached.
- **symbol:** there's no `super` into the core `Symbol#to_json`. Under a
  strict State the name is written directly.

Spinel has a few gaps that json.rb and the compiler work around:

- `Struct.json_create` isn't inherited by a `Struct.new` class. `Loader`
  calls `klass.new(*v["v"])` for a Struct subclass itself.
- Core exception classes are missing from `Object.const_get`'s table.
  `Loader#__core_exception` maps the common names.
- Reopened Regexp methods are guarded methods of Object, and a reopened
  Exception's values carry builtin class ids. The C walk's `to_json` hook
  (`emit_obj_to_json_dispatch` in `src/codegen.c`) has an arm for each.
- `to_json` on a value the compiler knows is a Regexp or a Symbol is the
  compiler's builtin, which drops the State. `State#__emit` walks their
  `as_json`, which is all their `to_json` does.
- `pretty_generate` always uses the State walk, because the C pretty printer
  re-reads a program's `to_json` output and misses some of it.

## Known gaps and decisions

| item | status |
|---|---|
| `decimal_class:` | **done**: with it set, the C parser answers each float as its text and lists those Strings, so `Loader` converts exactly those (by identity) with `try_convert`, `BigDecimal()` or `new`. `BigDecimal` itself is blocked by spinel master taking over 8 minutes to compile `require "bigdecimal"`, a regression outside json. |
| `json/add/*` (core additions) | **done**, except two: the gem's files ship in `json/add/` (see below). |
| `json/add/bigdecimal` | **open**: compiling bigdecimal together with json takes over 5 minutes (the same slowdown makes two ruby/json tests time out). |
| `json/add/ostruct` | **left out**: it reopens OpenStruct, which spinel's built-in OpenStruct doesn't allow. |
| `freeze: true` | **done**: a Loader step (see parsing above). |
| `JSON::Fragment`, `JSON::Parser::Config`, `JSON.state` / `.parser` / `.generator` | **done** (json 2.10's API; the accessors answer the package's own classes, not `JSON::Ext`'s). |
| non-UTF-8 input (UTF-16/32) | **deferred**: spinel's `String#encode` knows UTF-8, ASCII-8BIT and US-ASCII only. |
| `JSON::GenericObject`, OpenStruct subclasses | **left out**: spinel's OpenStruct is built in and can't be subclassed. |
| speed of the options walk (Ruby compiled to C) | **to measure** once the feature set is close to parity. |
| `Object#extend`, anonymous `Class.new` fixtures | **never**: refused by spinel by design. |

## Status

Measured against ruby/json v2.18.0's own test suite: tomash/spinel-stdlib's
`tools/unit_lite` extracts each test method of `test/json/*_test.rb` into
one program (173 of them), and `tools/rubyspec/run.sh` classifies each.
HARNESS-SKEW is a program CRuby 4.0.9 itself fails in its extracted form;
the other 154 count.

| | PASS | FAIL | ERROR | REJECT | HARNESS-SKEW |
|---|---|---|---|---|---|
| master before the package (9a7ce9675) | 12 | 11 | 35 | 96 | 19 |
| the package (#13108..#13237, 514a84924) | 74 | 15 | 24 | 41 | 19 |
| with Fragment, Parser::Config, `JSON.state`, `freeze:` | 85 | 14 | 20 | 35 | 19 |
| with core subclasses' `#to_json` / `#to_s`, key `#to_s` checks | **92** | 8 | 20 | 34 | 19 |

No program that passed before fails at a later row.

What is left, by cause:

- Outside this package, in the compiler or runtime (50):
  - `Object#extend` / `singleton_class` (21): nearly all of
    `json_common_interface_test`, whose setup extends an object.
  - `String#encode` to UTF-16 (14): spinel has UTF-8, ASCII-8BIT and
    US-ASCII only; non-UTF-8 input is a decision above.
  - `eval` of a runtime string (3), `GC.stress` (3), an anonymous String
    subclass's `new` (2), `Integer#chr` with an encoding (1), "cannot trace" (2),
    a 100-digit Integer without `--int-overflow=promote` (1), a test helper
    the compiler cannot call (`invalid_object`, 1), and `remove_method`
    outside a class body (1).
- In this package (2): `JSON::GenericObject` and an OpenStruct subclass as
  object_class (see the decisions above).
- Wrong answers (8 FAIL, plus 2 ERRORs that are assertion failures or
  messages): a String subclass as a Hash key (spinel's Hash keeps such a
  key as a plain String, so its class's `#to_s` and `#to_json` are not
  reached), `State#frozen` setters found by reflection, State depth
  errors, error snippets, invalid surrogates.
