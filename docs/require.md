# `require` in Spinel

Spinel is a *subset* of Ruby: a program that compiles and runs under Spinel
should behave the same under CRuby. One place Spinel used to be a *superset*
instead was `require`. Some stdlib that CRuby gates behind a `require` --
`StringIO`, `IO#winsize`, and friends -- was always available in Spinel, so code
that forgot the `require` ran under Spinel but raised `NameError` /
`NoMethodError` under CRuby. **Strict require** closes that gap.

This document describes how `require` works today, which stdlib needs which
`require`, and how features are resolved. The planned package system is sketched
under [Planned](#planned) at the end.

## `require` vs `require_relative`

They are different mechanisms and stay distinct:

| form | resolves to | when |
|---|---|---|
| `require_relative "path"` | a project-local file, compiled into the program's load graph and executed at the `require_relative` call | resolved at compile time; an unresolved file raises `LoadError` at runtime (see [`--strict-require`](#unsatisfiable-requires) for compile errors) |
| `require "name"` | a named **feature** (bundled stdlib, native, `-I` / project file, or package) | resolved at compile time; an unresolved feature raises `LoadError` at runtime (see [`--strict-require`](#unsatisfiable-requires) for compile errors) |
| `Kernel.require "name"` / `::Kernel.require "name"` | the same as the bare `require` | as above; any other receiver (`obj.require`) is an ordinary method call |

Spinel is a whole-program ahead-of-time compiler: every statically reachable
`require` and `require_relative` target is parsed and compiled ahead of time
into the binary, and no directory is searched at runtime. Each file's
top-level statements and definitions execute once when its `require` runs,
matching CRuby's load order and `$LOADED_FEATURES`. `$LOAD_PATH` (`$:`, `$-I`)
is still an Array of Strings the program can read and change, but it starts
empty and runtime changes to it do not search the filesystem. Under
`--strict-require` (and `spin build`), a `require` that names something Spinel
cannot provide is reported when you compile instead of raising `LoadError` at
runtime. See [Unsatisfiable requires](#unsatisfiable-requires) for exceptions.

## Strict require

Strict require makes require-only stdlib unavailable unless you `require` it,
matching CRuby. It is currently **opt-in**: pass `--strict-require`, or set the
environment variable `SPINEL_STRICT_REQUIRE=1`, when compiling. With it off (the
default today) the old always-available behaviour is preserved. The gate is
expected to become the default at a future release boundary.

```sh
spinel --strict-require myprogram.rb
SPINEL_STRICT_REQUIRE=1 spinel myprogram.rb   # the same switch
```

`spin build` always compiles with the gate on: inside a resolved dependency set
the universe is known, so a `require` that resolves to nothing is a bug rather
than something to warn past. `spin flags` hands the flag to a build driven from
outside spin, which is why it has a flag spelling at all -- an environment
assignment cannot ride inside a flag string.

### Require-only stdlib

These are provided by Spinel but, like CRuby, only after their `require`:

| `require` | what it enables | without the require (gate on) |
|---|---|---|
| `require "stringio"` | `StringIO` | uninitialized constant |
| `require "strscan"` | `StringScanner` | uninitialized constant |
| `require "json"` | `JSON.generate`, `JSON.dump` | uninitialized constant |
| `require "csv"` | `CSV` (with `CSV::Row` / `CSV::Table`) | uninitialized constant |
| `require "monitor"` | `Monitor` (`#synchronize`) | `NameError` (uninitialized constant) |
| `require "socket"` | `TCPServer`, `TCPSocket`, `UDPSocket`, `UNIXServer`, `UNIXSocket`, `Socket`, `Addrinfo` | `NameError` (uninitialized constant) |
| `require "pathname"` | `Pathname` | uninitialized constant |
| `require "pathname"` | `Pathname()` (the `Kernel` conversion method) | `NoMethodError` |
| `require "io/console"` | `IO#winsize`, `IO#winsize=`, `IO#raw`, `IO#raw!`, `IO#noecho`, `IO#cooked`, `IO#cooked!`, `IO#getch`, `IO.console`, and from `packages/io/io/console.rb`: `IO#echo=`, `IO#echo?`, `IO#getpass`, `IO#iflush`, `IO#oflush`, `IO#ioflush`, `IO#beep`, `IO#cursor`, `IO#cursor=`, `IO#goto`, `IO#goto_column`, `IO#cursor_up` and the other moves, `IO#erase_line`, `IO#erase_screen`, `IO#clear_screen`, `IO#scroll_forward`, `IO#scroll_backward` (refused at compile time: `IO#console_mode`, `IO#console_mode=`) | `NoMethodError` |
| `require "io/console/size"` | `IO.console_size`, `IO.default_console_size` | `NoMethodError` |
| `require "time"` | `Time#iso8601`, `Time.parse`, `Time.strptime` | `NoMethodError` |
| `require "bigdecimal"` | `BigDecimal`, `BigDecimal()` (a minimal subset: see `packages/bigdecimal/bigdecimal.rb`) | `NoMethodError` (`BigDecimal()`) |

`socket` is the strictest of these: its `require` is mandatory even with the
gate **off**, because CRuby itself only defines `TCPServer` / `TCPSocket` after
the require, and growing the constants unconditionally would diverge from
CRuby's `NameError`. What the two classes actually cover is in
[limitations.md](limitations.md#sockets).

A library loads itself and nothing else. CRuby's stdlib files often require
others as an implementation detail (`csv` pulls in `stringio` there, so a
program that requires csv can name `StringIO` without saying so), and Spinel's
version of the same library has no reason to make the same internal choice.
Require what the program actually uses.

Two shapes, which set what the failure looks like:

- A feature that **defines a class/module** (`stringio`, `strscan`, `json`,
  `monitor`): without the `require` the constant is undefined.
- A feature that **extends a core class** (`io/console` adds `IO#winsize`,
  `time` adds `Time#iso8601`): without the `require` the method is undefined.
  The rest of `IO` and `Time` are core and always available -- only the gated
  method needs the `require`.

```ruby
# gate on, no require:
StringIO.new("x")     # error: uninitialized constant StringIO
STDOUT.winsize        # error: undefined method 'winsize'

# correct:
require "stringio"
require "io/console"
StringIO.new("x").read
STDOUT.winsize
```

### Unsatisfiable requires

If a feature or relative file is missing, the call raises `LoadError` when
it runs. By default the compiler warns about the missing file. A call
guarded by `rescue LoadError` can handle it without a warning.

With `--strict-require`, that warning becomes a compile error in the main
file and in files the compiler can prove will load. For example, a strict build
of a `main.rb` that starts with `require "missing_feature"` reports

```
spinel: /path/to/main.rb:1: cannot load such file -- missing_feature (require "missing_feature")
```

Putting that call inside a method in `main.rb` still fails the strict
build. Now move it to `extra.rb` and let `main.rb` load it only with
`require_relative "extra" unless ARGV.empty?`. The compiler cannot prove
that `extra.rb` will load, so even a strict build warns and the missing
require raises `LoadError` only if it runs.

Spinel also treats a load in a method, a block or a `begin` with a
`rescue` clause as deferred. For example, a `rescue LoadError` around
`require_relative "extra"` can catch the error from inside `extra.rb`.
If another chain of loads from the main file reaches `extra.rb` without
a deferred step, the strict build fails again.

`require`, `require_relative`, and `autoload` calls inside branches ruled out by
provably fixed compile-time guards (`RUBY_ENGINE`, `RUBY_PLATFORM`,
`RUBY_VERSION`, `RbConfig::CONFIG["host_os"]` when RbConfig is the builtin's,
target-fixed `defined?`, or `-D NAME[=VALUE]`) are pruned before require
resolution, so cross-runtime libraries can guard CRuby/server-only requires
cleanly even under `--strict-require`. A regexp of plain alternatives against
one of those (`RUBY_PLATFORM =~ /mswin|mingw/`, `!~`, `match?`) is read the
same way, and so is a `case` on one whose `when`s are such regexps or fixed
values, as a library picks its terminal layer by the host OS: the branches that
do not run on the target are dropped with their requires. A match sets `$~`,
so `=~`, `!~` and a regexp `when` are left to run time in a frame that reads
the match state (`$~`, `$&`, `$1`, `Regexp.last_match`); `match?` sets nothing.

A few `require`s name a capability Spinel already provides as core, and are
**tolerated** as a no-op (modern CRuby treats them as already-loaded too):

- `require "thread"` (Thread, Mutex, Queue are core)
- `require "enumerator"` (Enumerator is core)
- `require "fiber"` (Fiber is core)

### Pre-installed packages (the carved-out stdlib)

Some stdlib ships with Spinel as Ruby source and is spliced when required --
`set`, `forwardable`, `optparse` (the bundled release with a few hunks; see `packages/optparse/README.md`), `erb`, `csv`, `pathname`, `digest`, `base64`,
`fileutils`, `tmpdir`, `etc` (`getlogin`, the user and group lookups by name or id, and `passwd` and `group` with a block; see `packages/etc/etc.rb`), `syslog` (CRuby's Syslog module over syslog(3), without `syslog/logger`; see `packages/syslog/syslog.rb`), `fcntl` (the Fcntl constants, each the platform's value), `rbconfig/sizeof` (`RbConfig::SIZEOF` and `RbConfig::LIMITS`, the target C compiler's sizes and limits), `io/nonblock` (`IO#nonblock?` and `#nonblock=`; the block form `#nonblock` raises NotImplementedError), `zlib`, `open3` (the capture forms), `pty` (`PTY.spawn`; not on
wasm32-wasi, which has no fork), `fiddle` (where libffi is,
like `ffi`),
`benchmark` (CRuby's own gem, unmodified), `shellwords` (likewise), `find` (likewise, but for one line; see its note),
`getoptlong` (the bundled gem, unmodified; pinned in `packages/getoptlong/README.md`),
`observer` (the bundled gem, unmodified; pinned in `packages/observer/README.md`),
`abbrev`,
`prime` (the bundled gem with a few changes; see `packages/prime/README.md`),
`matrix` (the bundled gem with a few changes; see `packages/matrix/README.md`),
`tsort` (ruby/tsort's, without its documentation),
`did_you_mean` (its spell checker and formatter; see `packages/did_you_mean/README.md`),
`fileutils`, `tmpdir`, `zlib`, `logger` (a compact implementation of its API),
`benchmark` (CRuby's own gem, unmodified),
`bigdecimal` (a minimal subset, see `packages/bigdecimal/bigdecimal.rb`),
`rexml` (`require "rexml/document"`: REXML's parser and tree API without DOCTYPE or XPath beyond child paths; see `packages/rexml/rexml/document.rb`),
`singleton` and `timeout` (compact implementations of their API; `Timeout.timeout`
interrupts through `Thread#raise`, so not on the main thread yet),
`psych` and `yaml` (`YAML = Psych`, as CRuby's yaml.rb: loading and dumping
in Ruby with Psych's scalar rules and libyaml's emitter choices; what is
left out is listed at the top of `packages/psych/psych.rb`)
(plus the `stringio`/`strscan`/`json` marker shims for their C-backed
features). `net/http` and `uri` are there, `resolv` (address lookup over the
hosts file and the system resolver; see `packages/resolv/resolv.rb`), `net/smtp` (ruby/net-smtp with
`net/protocol`, vendored in `packages/net`; see its README.md), and so
is `openssl` -- the one that is conditional: it is glue over the system libssl, so it exists only where those
headers did at build time, and `require "openssl"` is otherwise the
unsatisfiable require it is for any library Spinel does not carry. Where the
build found a keg-only OpenSSL (Homebrew's `openssl@3` or `openssl@4`), the compiler records
that library directory and links a program's `-lssl -lcrypto` against it, so
no `LIBRARY_PATH` is needed after `make`. Each lives as an ordinary
spinelgem under `packages/<name>/` beside the compiler (`packages/set/set.rb` with
its `spin.toml`); `lib/` holds only the C runtime. The `require` pulls in
the package's file like any other package -- pre-installed just means no fetch.

Three of these are also spliced **implicitly**, because CRuby provides them
with no require at all: a program that references `Set` (or calls `.to_set`)
anywhere, in the entry file or in a file it requires, gets `require "set"`
prepended, one that references `IO::Buffer` gets `require "io/buffer"`
(packages/io) the same way, and one that calls `String#unicode_normalize`,
`#unicode_normalize!` or `#unicode_normalized?` (or names one as a Symbol)
gets `require "unicode_normalize"`. Writing the require explicitly is fine
too -- the splice only fills it in when absent.

A fourth, `packages/detailed_message`, is the runtime's own and has no require
to write: a program that defines a method named `detailed_message` gets it, and
`Exception#full_message` and the report of an uncaught exception then show what
that method answers.

`packages/unicode_normalize` is CRuby's own implementation over the tables
CRuby generates from the Unicode data, so a program that normalizes carries
them (about 160 KB of string data, built into Hashes as the package loads)
and one that does not carries none. Its `tables.rb` is generated by
`tools/gen_unicode_normalize_tables.rb` from the tables of the CRuby that
runs it, one String per table rather than CRuby's Hash literals of thousands
of entries, which compile in about a second instead of over a minute.

`require "time"` is the runtime's C, except in a program whose code calls
`Time.parse` or `Time.strptime`: that one also gets CRuby's time.rb
(`packages/time`) spliced in, which reads those through `Date._parse` and
`Date._strptime` and so brings in `date`. A program that only formats keeps
its C and its size.

## Providing your own feature

You can provide a feature yourself and have `require "name"` resolve it, through
the same mechanism as bundled stdlib. Pass `-I <dir>` (like `ruby -I`) to add a
feature search root, then a `require` resolves against it:

```sh
spinel -I mylibs main.rb
```

The `-I` roots are searched before the packages bundled with the compiler (`packages/`), so a project's own package of the same name as a bundled one (an `openssl` of its own, say) is the one a `require` reaches. The compiler's `lib/` comes first and is not shadowed.

A feature name is a path, looked up in each `-I` root in two forms:

- **single file** -- `require "thing"` → `mylibs/thing.rb` (the CRuby form);
- **colocated directory** -- `require "thing"` → `mylibs/thing/thing.rb`, so a
  feature's sources (`.rb`, later its `.c`/`.rbs`) share one directory.
  `require "my/thing"` → `mylibs/my/thing.rb` or `mylibs/my/thing/thing.rb`.

Pure Ruby needs only the `.rb`: it is spliced into the whole-program compile and
Spinel infers types from it like your own code, so no manifest or `.rbs` is
required (an `.rbs` is optional, to pin the public surface). If no root supplies
the feature, see [Unsatisfiable requires](#unsatisfiable-requires).

**A spin package is already in the colocated form.** A package named `curses`
lives at `<pkgs>/curses/curses.rb`, so `-I <pkgs>` resolves `require "curses"`
against it -- with no project file and no `spin` involved -- and one root serves
every package under it. Its carried C reaches the link line through the
compiler's repeatable `--link`:

```sh
spinel -I spin/packages --link ~/.cache/spin/native/curses-0.1.0-cc/sp_curses.o app.rb
```

The root has to be the directory the package sits *in*. `-I .` at a repository
root whose packages live under `spin/packages/` looks for `./curses.rb` and
`./curses/curses.rb`, finds neither, and leaves the `require`
unresolved. Working out which roots and which objects
a dependency set implies is what [`spin flags`](spin.md#building-outside-spin)
does for you.

### Shipping a data file with a library

A library can read its version with
`File.read(File.expand_path("../VERSION", __dir__))`. To keep the binary
working after the library directory is removed, select the file at build time.

```sh
spinel -I example/lib --embed-file="$(cd example && pwd -P)/VERSION" app.rb
```

Each `--embed-file` takes one regular file of at most 1 MiB; give the option
once for each file to embed. Give its absolute path with a leading slash. Its
contents become part of the binary, so use it only for public data and rebuild
when the file changes.

Only whole-file `File.read` and `File.binread` calls in files loaded by
`require` or `require_relative` can use the snapshot. The path must match
exactly as an absolute literal or resolve to it through
`File.expand_path("...", __dir__)`. Reads in the main program, computed paths
and reads with a length or offset still run normally.
Without the option all reads take place at runtime.

When the option is given at least once, the build tells you about both
sides. Each such read whose file was not selected is warned once, with the
option that would embed it:

```
spinel: warning: /path/lib/example.rb:3 reads /path/VERSION at run time; --embed-file=/path/VERSION would embed it
```

and a selected file that no such read names is warned too, since the option
then embeds nothing:

```
spinel: warning: --embed-file=/path/DATA: no whole-file read in a required library names it; it is not embedded
```

### Planned

- C in a feature is reached through [FFI](FFI.md) today (wrapping an existing
  library); a planned in-TU mode will let a feature's own C be inlined without a
  link boundary.
- A default vendored root and a project manifest will sit on top of `-I`, so
  packages resolve without passing `-I` by hand.
- Feature directories (a `-I` root, a vendored package) are read-only inputs:
  Spinel never writes build artifacts next to a feature's sources. A C-backed
  feature's compiled objects go to a separate build cache, so a feature tree can
  be shared or mounted read-only.
- Spinel's own require-only stdlib will eventually be carved out of the
  compiler into ordinary feature packages, resolved exactly like a third-party
  one.
