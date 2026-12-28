# Inline RBS comments

Spinel reads type annotations from Ruby comments using
[ruby/rbs inline syntax](https://github.com/ruby/rbs/blob/e84e0724656b2ffd1c4f11f893e75b27aadddaf3/docs/inline.md).
Inline RBS is enabled by default; `--no-inline-rbs` disables it.

```ruby
class Bag
  EMPTY = [].freeze

  attr_reader :count #: Integer

  # @rbs @items: Array[Integer]?

  #: (Array[Integer]) -> void
  def initialize(items)
    @items = items
    @count = items.size
  end

  #: () -> Array[Integer]
  def items = @items || EMPTY
end
```

Inline annotations use the [`--rbs`](rbs-extract.md) type mapping and
pinning rules. When both forms apply to a declaration, they produce the
same generated C.
CRuby ignores these comments, so they do not change CRuby's behavior.

## Through the compiler

![RBS declarations in the Spinel compiler](rbs-compilation.svg)

The parser attaches inline declarations to Ruby AST nodes. The analyzer
registers classes and methods, then applies supported declarations before
inference. External `.rbs` signatures enter the same pinning stage.
Inference determines the remaining types, and the compiler emits C for the
native executable.

## What an annotation does

An applied annotation uses the existing RBS seed trust model:

1. **It asserts a type.** A contradictory value that the compiler can see
   causes a compile error at the store. See
   [Contradictions](rbs-extract.md#contradictions).
2. **A seeded parameter converts its argument** on a dynamic call.
   Conversion depends on the parameter type. For example, an `Integer`
   parameter of an `--ext-entry` or `--ext-class` method converts a boxed
   String with `String#to_i`. In another method, an `Integer` parameter
   that a boxed argument reaches takes the box: the box can hold an
   Integer past the 64-bit slot. A seeded object or pointer parameter can
   raise `TypeError` on a failed type check.
   The same conversions apply to a boxed subject passed by `when` or a
   pin to the program's `===` or to the `==` called by `Kernel#===`.
3. **With `-DSP_RBS_CHECK`**, boxed values that narrow into pinned slots
   undergo tag checks. A mismatch aborts the program. See
   [Checking seeds](rbs-extract.md#checking-seeds).

A container return annotation (`#: (String) -> Hash[String, String]`,
`-> Array[Integer]`) on a method whose body answers a boxed value is the
exception to 3: the return is always checked to be a Hash (an Array), in
every build, and a value that is not raises `TypeError` (see [A container
return whose body answers a boxed
value](rbs-extract.md#a-container-return-whose-body-answers-a-boxed-value)).

Without these checks, a false annotation that the compiler cannot disprove
can reinterpret a value incorrectly. Write annotations that describe the
program, as with external RBS signatures.

A contradiction names the store and the annotation:

```
spinel: meter.rb:9: inline RBS annotation contradicted: @reading is declared Integer at meter.rb:6 but this assigns String
```

Runtime checks retain the existing `--rbs seed violated` wording. The
compiled program does not retain the annotation's source location.

Unannotated slots remain inferred. Spinel does not replace missing
annotations with ruby/rbs's default `untyped` signatures.

## Supported forms

| Form | Example |
|---|---|
| Leading method signature | `#: (Integer, String) -> bool` |
| No parameters | `#: () -> void` or `#: -> void` |
| Leading `@rbs` signature | `# @rbs (Integer) -> Integer` |
| Indented continuation | `#: (Integer,` followed by `#   String) -> void` |
| `#\|` continuation | `#: (` followed by `#\|   Integer,` and `#\| ) -> void` |
| Named parameter and return lines | `# @rbs x: Integer`, `# @rbs return: String` |
| Trailing return on a regular method | `def m(x) #: Integer` |
| Leading signature on an endless method | `#: (Integer) -> Integer` above `def m(x) = x` |
| Class method in a class or module | A leading signature above `def self.m` |
| Method in `class << self` | A leading signature above `def m` directly inside it, as for `def self.m` |
| Method modifier | A leading signature above `private def m(x)` |
| Skip a method annotation | `# @rbs skip` |
| Trailing attribute type | `attr_reader :name, :title #: String` |
| Standalone class/module-body ivar | `# @rbs @name: String`, separated from the next declaration by a blank line |
| Type alias | `# @rbs type word_list = Array[String]` at the top level or in a class or module body |

The supported types match `--rbs`: `Integer`, `Float`, `String`, `Symbol`,
`bool`, `nil`, `untyped`, program classes, `Array[T]`, `Hash[K, V]`,
`T?`, unions as boxed values, `singleton(C)`, non-generic type aliases
(`# @rbs type word_list = Array[String]`, resolved by lexical scope to a
fixpoint across declarations and files, with cycle detection, identically to
`--rbs`), the literals `true` and `false` (as `bool`), and `self` (or `instance`) in a class's instance
method, which is that class (`-> self` and `-> self?` in `class String` are
`-> String` and `-> String?`); a `void` return is accepted and pins nothing (it says
the value is unused, not what it is). So is a `top` or `boolish` (core's
`type boolish = top`) parameter or return: it admits any value, so that
slot is left to inference and the rest of the signature applies, as with
`--rbs`. As a type argument (`Hash[Symbol, top]`) `top` is a value of any
type, as `untyped` is. So is a type naming a type variable core RBS declares for the
builtin generic a reopening opens (`Elem` of `Array`, `Enumerable`,
`Range` and `Struct`, `K` and `V` of `Hash`, `A` of `Set`): `Elem`,
`Elem?` or `Array[Elem]` in `class Array` is the receiver's element type,
which no one type stands for, so that slot pins nothing and the rest of
the signature applies, as with `--rbs`, where `class Array[Elem]` declares
the variable. See
[Type vocabulary](rbs-extract.md#type-vocabulary).

A method uses one signature: a method type or named parameter and return
lines. Method-type parameters match Ruby parameters by position and keyword
name. Required, optional and trailing positional parameters and keywords,
including optional keywords, can receive pins; each positional takes the
signature's type of its own kind in order, so `(Integer, ?String, *Symbol,
Float)` describes `def m(a, b = "", *c, d)`. A rest or `**` parameter stays
the array or hash its arguments are gathered into, as with `--rbs`. One
optional positional past the def's own, where the def has a rest and no
trailing positionals (`(Symbol, ?untyped)` for `def fetch(key, *default)`),
describes what the rest gathers and pins nothing, as with `--rbs`.
A method that forwards with `...` (`def self.parse(...)`, `def m(a, ...)`)
takes the signature's return type, and each named positional ahead of the
`...` takes the signature's leading positional in its place, required ones
first. The rest of the signature describes the arguments passed on, which
the called method types, so they pin nothing, as with `--rbs`.
A block type in the signature (`#: (Integer) { (String) -> bool } -> Integer`) is
accepted and not seeded, as with `--rbs`: the block's parameters and result
stay inferred from the yields and calls, and the positional, keyword and
return types apply. A Ruby block parameter is inferred in the same way.
A Proc type in a parameter or return slot (`#: (String, ^(Integer) -> void) -> Integer`,
also `(^(Integer) -> void)?` and `# @rbs cb: ^(String) -> void`) is accepted and
not seeded, as with `--rbs`: that slot stays inferred from the calls and the
body, and the other parameter and return types apply.

## Where an annotation attaches

- Leading comments must form a consecutive block at the same column,
  immediately above the declaration. A blank source line breaks attachment.
  Ordinary comments can share the block. Indented text continues an RBS line.
- Methods must belong to a static `class` or `module` declaration, or be
  a receiverless `def` at the top level (see below). This includes
  reopened declarations and `def self.m` inside them.
- A trailing `#:` return attaches to the line that ends a regular method's
  parameter list. An endless method needs a leading signature.
- Attribute types attach only after the `attr_reader`, `attr_writer`, or
  `attr_accessor` call. Leading types do not annotate attributes.
- A class-body `# @rbs @x: T` applies when its block is standalone,
  including in statementless (annotation-only) class and module bodies.
  A following method, attribute, or constant consumes an adjacent block
  without an ivar pin. Separate the ivar block with a blank source line.
  It declares the instances' variable. The class object's own of the same
  name (a class method's or the class body's `@x`) is not declared by it: a
  use there that the declared type does not fit drops the pin, and the slot
  takes its type from the writes. `--strict-rbs` refuses that program, as the
  pin is widened, and an instance's write that contradicts the declaration.
- An `Array` or `Hash` return of a method whose body ends in `@x` or
  `@x ||= ...` types the variable too, unless the other side of the class (its
  instances for a class method, the class object for an instance method) uses a
  variable of the same name that is not declared with that very type. Neither
  the variable nor that return is pinned then.
- A `# @rbs type name = T` alias applies at the top level or directly inside
  a static `class` or `module` body (whether standalone or immediately above
  another declaration). Generic type aliases (`# @rbs type box[T] = ...`),
  cyclic or unmappable aliases, and aliases inside a method body, block, or
  `class << self` warn and are ignored.
- A def directly inside a class or module body's `class << self` is that
  class's method, and its signature applies as a `def self.m`'s. The other
  declarations of `class << self` (attributes, `@x` declarations, constants)
  belong to the singleton class and receive no pins.
- A def at the top level is a method of `Object`, and its signature applies
  as `class Object` with the same method in a `--rbs` file does. A def in a
  block or lambda at the top level and a top-level `def self.m` receive no pins.
- `class << obj` for another `obj`, non-self singleton
  receivers, and dynamic `Class.new`, `Struct.new`, or `Data.define` bodies receive no pins.
  Explicit-receiver `C.class_eval` blocks receive no pins. Receiverless
  `class_eval` inside a static declaration retains that declaration's context.
- Spinel reads the entry file and required Ruby files as it parses them.
  It does not read Ruby files from an `--rbs` directory or comments inside
  source strings passed to `class_eval`.

These placements follow the
[ruby/rbs visitor](https://github.com/ruby/rbs/blob/e84e0724656b2ffd1c4f11f893e75b27aadddaf3/lib/rbs/inline_parser.rb)
and its
[attachment tests](https://github.com/ruby/rbs/blob/e84e0724656b2ffd1c4f11f893e75b27aadddaf3/test/rbs/inline_parser_test.rb).
In particular, the tests leave endless-method trailing returns untyped.
One placement departs from it: ruby/rbs reads a def in `class << self` as an
instance method of the class, and Spinel reads it as the class method it is.

Builtin runtime classes also work inside containers: `Array[Time]`,
`Array[Regexp]`, `Array[MatchData]`, and `Hash[Symbol, Time]` retain
their annotations. Their elements use boxed storage; this does not add
element-class checking or enable top-level pins for every builtin class.

`Array[Foo]`, `Array[Array[Integer]]` and `Array[Array[Float]]` in a method
signature are requests rather than pins (see
[rbs-extract.md](rbs-extract.md#arrayarrayinteger-and-arrayarrayfloat-on-an-instance-variable)):
the parameter or return keeps the type the compiler infers for it, and the
signature's other types apply.

## Diagnostics and limitations

An error stops compilation. Unsupported signatures never apply only some
of their types. Warnings leave annotations unapplied, except that an
overridden return can remain inferred while supported parameter types apply.

| Situation | Response |
|---|---|
| Malformed `# @rbs` annotation | Error with the parser's message and source position |
| A `#:` comment that does not parse | Warning at the comment's first line; ignore the comment |
| Two signatures for one method, or duplicate parameter annotations | Error naming both locations |
| Conflicting applied inline or external declarations | Error naming both locations |
| Unseedable types: literals other than `true` and `false`, interfaces, tuples, records, procs nested in another type (`Array[^() -> void]`; a Proc parameter or return is left inferred, above), `class`, `self`/`instance` outside a class's instance method, type variables (but a builtin generic's own, above) | Warning; ignore the whole annotation |
| Unknown program class, such as `Regexp` at top level or `Array[UnknownTime]` (a builtin class with values of its own, such as `Time` or `File`, applies, and so do `Range` and an exception class: see [Type vocabulary](rbs-extract.md#type-vocabulary)) | Warning naming the type as written; ignore the whole annotation |
| Positional kinds that differ from the method's (`(?Integer)` for `def m(x)`), or a destructuring parameter | Warning; ignore the whole signature |
| Overloads, `...`, generic method signatures, generic type aliases, and superclass/mixin type arguments | Warning; ignore the annotation |
| Constants, cyclic or unmappable type aliases, and class/module declarations (generic classes, module self types) that have no analyzer pin | Warning; ignore the annotation |
| Unattached annotations and unsupported placements | Warning with the reason; no pin |
| Return of a method overridden by a related class | Apply when every definition in the class override family declares the same mapped return type and nilability; otherwise warn, leave the return inferred, and apply supported parameter types, as with `--rbs` |
| Module methods copied through `include`, `extend`, or `prepend` | Applied to each per-class copy, as with `--rbs` |
| Annotated method replaced by a later unannotated or unsupported definition | Warning naming the replacement; ignore the original annotation |

Container return pins on overriding readers must agree with existing ivar
declarations, including inherited declarations from `--rbs`; a disagreement
is refused before the ivar declaration can be replaced.

A `module_function` or `extend self` method can receive a pin because its
function serves every caller. Other module methods copied into classes
need separate analyzer support.

Warnings use this format:

```
spinel: FILE:LINE:COL: warning: inline RBS: ... is not applied: ...
```

The column identifies the comment's `#`. Type names retain their source
spelling.

Prose, RDoc directives such as `#:nodoc:` (or `#:nodoc`
without its closing colon), ordinary documentation tags,
magic comments, and `# spinel:` directives are not annotations. Strings,
heredocs, regexps, and `=begin`/`=end` blocks do not supply annotations.

The compiler links the vendored ruby/rbs 4.3.0 grammar after `make deps`.
A build without that parser warns once and skips inline annotations.

## With `--rbs`

Inline and external signatures can coexist. Declarations for the same slot
must agree. Agreement produces the same C as either declaration alone;
disagreement stops compilation and names both locations.

This also applies to annotated methods in reopened classes. Comparison
uses the full type: `Array[Foo]` differs from `Array[Bar]`, and `Integer`
differs from `Integer?`. Ignored annotations do not participate.

Conflicting external `.rbs` declarations fail before comparison with inline
annotations. An inline annotation does not select between them.

## Turning it off

`--no-inline-rbs` disables inline parsing, pins, and diagnostics.
External `--rbs` signatures still apply. Use this option when source
annotations are not trusted to describe the compiled program.

## Strict mode (`--strict-rbs`)

By default, Spinel keeps `--rbs` and inline RBS contradictions narrow so
that programs whose container pins widen or whose call sites fall back to
runtime `TypeError` checks still compile.

Pass `--strict-rbs` to turn RBS contract violations into compile-time
errors with the offending Ruby `FILE:LINE` (for both external `--rbs`
signatures and inline annotations):

- A call site, parameter default, instance-variable write, attribute
  writer, Struct/Data constructor, or return whose static type does not
  fit an RBS-pinned slot (for example passing `Hash[String, Integer]` or
  `Hash[String, untyped]` to a `Hash[String, String]` parameter, or an
  unrelated class `Bar` to a `Foo` parameter) is refused at compile time
  instead of emitting a guaranteed runtime `TypeError`.
- A container pin dropped or widened away from its declared
  representation (such as a boxed value or `Hash[untyped, untyped]`
  reaching a `Hash[String, String]` parameter, return, or instance
  variable) is refused at the offending site.
- An inherited instance-variable pin dropped because an ancestor holds
  the slot with an incompatible layout is refused instead of warning.

```
spinel: app.rb:7: --strict-rbs: inline RBS annotation contradicted: parameter h of send_headers is declared Hash[String, String] at app.rb:2 but this call passes Hash[String, Integer]
```

Valid subtyping (`Hash[String, String]` into `Hash[String, untyped]`,
`Array[Integer]` into `Array[untyped]`, subclass into ancestor, empty
container literals `{}` and `[]`) and polymorphic dispatch arms where
only one receiver class mismatches continue to compile. Without
`--strict-rbs`, compiler behavior is unchanged.

## What a signature buys

An annotation gives the compiler a type inference could not find. Where
inference already has the type it changes nothing; where it does not, a
slot that was a boxed value -- a tagged value every operation on which is
dispatched at run time -- becomes the declared C type.

`benchmark/bm_rbs_items.rb` is one such call site. `Bag#items` returns
`@items || EMPTY`, and some bags hold no array, so without its
`#: () -> Array[Integer]` the `.size` in the hot loop compiles to
`sp_poly_size`, a dispatch on a boxed value; with it, to
`sp_IntArray_length`. `make bench-rbs` (`tools/rbs_bench.rb`) builds that
program without RBS, with the annotation, and with the same signature
through `--rbs`, and beside them `benchmark/bm_rbs_items_control.rb`, the
same loop over a method inference already types precisely. On one Linux
x86-64 machine, gcc 14 at `-O2`, 21 interleaved runs of 200 million
iterations each (load average about 5 on 32 cores):

| Build | Hot `.size` | Binary bytes | `.text` bytes | Median s | Min s | Max s |
|---|---|---:|---:|---:|---:|---:|
| no RBS (`--no-inline-rbs`) | `sp_poly_size` | 359,448 | 198,834 | 0.955 | 0.858 | 1.053 |
| inline annotation | `sp_IntArray_length` | 354,816 | 195,826 | 0.589 | 0.585 | 0.605 |
| same signature via `--rbs` | `sp_IntArray_length` | 354,816 | 195,826 | 0.591 | 0.586 | 0.601 |
| control | `sp_IntArray_length` | 350,600 | 194,674 | 0.173 | 0.169 | 0.185 |

The inline and `--rbs` builds are the same C, byte for byte, and the
control's C is the same with its annotation and without. Every build's
stdout, stderr and exit status equal CRuby's. The unannotated build is also
the noisy one: its runs spread from 0.86 to 1.05 s where the annotated ones
stay within 4%, and its fastest run is still slower than the annotated
builds' slowest. The distance left between the annotated loop and the
control is `@items || EMPTY` itself: the instance variable is still a boxed
value inside `items`, and is unboxed at the return.

These numbers describe one loop on one machine. They show what one
signature does to one call site; they are not a measure of how much faster
a program gets, which depends on how much of its time is spent in slots
inference could not type.
