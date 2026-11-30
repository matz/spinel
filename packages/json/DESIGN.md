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

1. The options Hash is read in Ruby, using `ParserOptions.prepare`, which
   is the gem's own code. As in the gem, `object_class`, `array_class` and
   `create_additions` all become a single `on_load` callback.
2. The C parser takes only flags it can act on by itself:
   `max_nesting`, `allow_nan`, `allow_trailing_comma`,
   `allow_control_characters`, `allow_duplicate_key`, `symbolize_names` and
   `freeze`. It returns plain Ruby values.
3. If there is an `on_load`, Ruby walks the result innermost-first and replaces
   each value with `on_load.call(value)`. The gem's C parser calls `on_load`
   in the same order, as each value is completed, so the results match:
   children before their container, and each object key ahead of its value.

## How generating works

`JSON.generate(obj, opts)` → `JSON::State.generate(obj, opts)`.

- **No options: C.** `JSON.generate(obj)`, `JSON.pretty_generate(obj)`,
  `JSON.dump` and a bare `x.to_json` run the C walk (`sp_json_val`,
  `sp_json_pretty`). When it meets an object with its own `#to_json`, it
  calls back into the program through the hook the compiler emits
  (`sp_obj_to_json_fn`).
- **Options or a State: Ruby.** `JSON::State#generate` walks the value in
  Ruby (`State#__emit`):
  - core values are handled in place;
  - a program object gets `obj.to_json(self)`, just as json calls it;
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
x.to_json(arg)     ->   JSON.__to_json(x, arg)        (json required, one argument)
```

`JSON.__to_json` builds a State from the argument (`State.from_state`) and
continues the walk. The pass skips `packages/json/json.rb` itself, where
`obj.to_json(self)` must stay the real call to the program's own method.
`x.to_json` with no argument is not rewritten and keeps the C path.

## What is deliberately not supported

TODO: fill in from the measured run (see "Status").

## Status

TODO: the ruby/json test-suite numbers before and after.
