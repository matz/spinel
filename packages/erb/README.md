# erb

`require "erb"`: the part of ERB that a compiled program can run. `erb.rb`
is Spinel's own; its header says what it renders.

`require "erb/compiler"`: `ERB::Compiler`, ruby/erb's own source at the
version CRuby 4.0 ships, and the `ERB#src` that runs it.

- Source: <https://github.com/ruby/erb>, release v6.0.7, commit
  `9907393a1f1dfc027e8e7f2a9f5fcc7c60632762`. `lib/erb/compiler.rb` is
  `erb/compiler.rb` here.
- License: Ruby's (`COPYING`) or the 2-clause BSD license (`BSDL`), both
  copied from that release.

`erb/compiler.rb` is unchanged except for these hunks:

| Where | Upstream | Here | Why |
|---|---|---|---|
| `warn_invalid_trim_mode` | `warn(message, uplevel: uplevel + WARNING_UPLEVEL)` | `warn(message)` | `warn` with an `uplevel:` that is no Integer literal is refused. The line has no `FILE:LINE: warning: ` before it; only `ERB::Compiler.new` with a wrong mode prints it |
| `WARNING_UPLEVEL` | `WARNING_UPLEVEL = Class.new { ... }.new(caller(0)).c` | nothing | `warn_invalid_trim_mode` does not read the constant here. The def in the block of its `Class.new` made spinel refuse a `class_eval(&block)` in a program that also requires `digest`, which has a class `Digest::Class` and a method `new` |
| `TrimScanner#scan_line`, `trim_line1`, `trim_line2`, `explicit_trim_line` | `line.scan(@scan_reg) do` | `line.to_s.scan(@scan_reg) do` | in a program that requires this file and compiles no template, `line` has no known type, and the C of `scan` with a block on it did not compile |
| end of the file | nothing: `ERB#initialize` compiles the template | `ERB#src`, which compiles it at the first call, with `make_compiler` and `set_eoutvar` | the package's `ERB` renders without the compiler, so a program carries the compiler only when it requires this file |

A compiled program cannot eval the source that `src` answers. It is for a
program that shows the source, writes it to a file, or hands it to an
interpreter. Without `require "erb/compiler"`, `src` raises
`NotImplementedError` naming the require.

`src` compiles the templates that `ERB.new` takes here: `trim_mode` nil
or `"-"`.

`src` calls `make_compiler` and `set_eoutvar`, the two methods a subclass
of CRuby's `ERB` overrides to give the compiler its own commands. CRuby
calls them in `ERB.new`. Here the first call of `src` calls them.

`require "erb/escape"`, `require "erb/util"` and `require "erb/version"`
each load `erb.rb`, which defines `ERB::Escape`, `ERB::Util` and
`ERB::VERSION`. `require "erb/def_method"` loads `erb.rb` too. A compiled
program has no `ERB::DefMethod`, which needs eval.
