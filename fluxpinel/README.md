# Fluxpinel

Fluxpinel is a Ruby implementation with two engines on one runtime:

- an interpreter, which runs all of the program from its source
- [spinel](https://github.com/matz/spinel), which compiles a part of the
  program ahead of time (AOT) to native code

A project starts in the interpreter, with no settings. It gets faster when
spinel compiles a larger part of it. The settings name that part, and the
source has no mark for it. spinel does not compile each form of Ruby.
`xpin check` tells the places that spinel refuses. Write those places
again, or keep their file out of the native part.

[docs/guidelines/concept.md](docs/guidelines/concept.md) tells what
Fluxpinel is for.

```sh
ruby app.rb        # the interpreter: no settings, no build
xpin build         # compile the part that the settings name
xpin run           # run the program the fastest way that is ready
```

## From the interpreter to native code, one step at a time

Each step adds lines to the settings. A step does not change the lines of
the step before it, and it adds no mark to the source. Remove the lines,
and the project is at the step before.

### Step 0: no settings

```sh
ruby app.rb
irb
```

The interpreter runs all of the program. All of Ruby that Fluxpinel has is
available: `eval`, `define_method`, `method_missing`. This step is the
most flexible one and the slowest one.

### Step 1: packages

```toml
# spin.toml
[dependencies]
nokogiri = "0.3"
```

A package of [spin](https://github.com/matz/spinel/blob/master/docs/spin.md),
the package tool of spinel, is a tree of source. The interpreter and the
native code use the same package. For a package that has C, `xpin build`
makes an interpreter with that C inside. Your code stays in the
interpreter.

### Step 2: one file of native code

```toml
# spin.toml
[fluxpinel]
native_root = "lib/native.rb"
```

```ruby
# lib/native.rb
require_relative "parser"
```

`native_root` names one Ruby file. The native part starts at that file.
Spinel compiles that file and each file that it requires. The interpreter
runs the remainder of the program, and calls the compiled classes by their
names.

### Step 3: more native code, and types

```ruby
# lib/native.rb
require_relative "parser"
require_relative "models/user"
require_relative "models/room"
```

Add a `require` to the file, and the native part becomes larger. Add RBS
signatures, and spinel keeps more values without a box. The settings do
not change at this step.

An Integer of a parameter or a return stays in a box, with a signature
too. A binary of `xpin build` turns a large Integer into a Bignum, as the
interpreter does, and the box is the cost of that.

### Step 4: a native program

```toml
# spin.toml
[fluxpinel]
native_root = "lib/native.rb"
main = "App.main"
```

The program starts in native code, at the method that `main` names. The
interpreter stays in the binary for the code that is Ruby at run time: a
plugin, a script of a user, a console.

### After step 4

A program that has no need of the interpreter builds with `spin build`
from the same `spin.toml`. The result is a binary of spinel alone.

### What each step keeps

- **The source does not name its step.** A file of the native part also
  runs in the interpreter. The settings name the native part, and the
  source does not. A file with a place that spinel refuses needs a
  change before it goes to the native part. `xpin check` lists the lines.
- **A step up does not break a call.** The interpreter calls each public
  method of a compiled class, with its keywords and its block. When
  spinel does not export a method (a private method is one example), the
  interpreter runs that method from its source on the compiled object.
  `xpin build` prints the count of such methods, and `xpin check` lists
  them. There is one limit. Such a method writes an instance variable
  only with a value that fits the field of the compiled class.
- **A method of the top level is one of the interpreter too.** spinel
  does not export such a method, so the interpreter runs its own copy
  from the source. It has no copy of a method that names a global
  variable or an instance variable of the top level, and `xpin check`
  lists such a method.
- **`xpin check` shows the next step.** It prints the step of the project,
  the files of the native part, each line that spinel cannot compile, and
  the count of the parameters and returns that have no type.
  `xpin check FILE` does the same for a file that is not in the native
  part yet. It builds nothing and takes less than a second.

## No wait before a run

`xpin run` does not make you wait for a build.

- When the native part is up to date, `xpin run` starts it.
- When the source is newer than the native part, `xpin run` starts the
  program in the interpreter immediately and builds the native part in the
  background. It prints one line that tells you so. `xpin status` shows the
  progress of the build.
- `xpin build` prints the time of the last build of the project first, so
  you know how long the build takes.

`on_stale` in `[fluxpinel]` changes the second rule: `"interpret"` (the
default), `"build"` (wait for the build) or `"ask"`. `notice = "off"`
stops the line.

A project with a package that has C always waits for the build: the
interpreter alone does not have that C.

`xpin run` runs `bin/NAME.rb`, as `spin run` does. The name can be absent
when `bin` has one program. Arguments of the program follow `--`.

## An executable for each program

```
$ xpin build --executables
$ build/xpin/bin/tally access.log queries/errors.rb
```

`xpin build --executables` makes an executable for each `bin/NAME.rb` of
the project too: `build/xpin/bin/NAME`. The executable has `bin/NAME.rb`
and each file that it requires. It needs no file of the project and no
Fluxpinel on the machine.

- The interpreter of the executable runs `bin/NAME.rb`. The file of
  `native_root` is native code.
- Each argument goes to `ARGV`. The executable takes no option.
- A file that the program loads from a path of `ARGV` stays a file of the
  machine. Change that file and run the executable again. No build is
  necessary.
- A change of a file that is in the executable needs a build.
- Each executable adds the time of one link to the build.

## Install

Fluxpinel installs with [rbenv](https://github.com/rbenv/rbenv) and
ruby-build. The build needs a C compiler, `make` and libffi. It does not
need another Ruby, and it takes about two minutes.

```sh
git clone https://github.com/hasumikin/fluxpinel ~/.rbenv/plugins/fluxpinel
rbenv install fluxpinel-1
cd my-project
rbenv local fluxpinel-1
```

The clone gives rbenv the definitions of the versions of Fluxpinel. Run
`git -C ~/.rbenv/plugins/fluxpinel pull` to get the definition of a new
version.

The version has four commands. They are one binary:

| Command | Function |
|---|---|
| `ruby` | The interpreter, with the command line of `ruby`. It reads no settings of the project. |
| `irb` | IRB on the interpreter. It reads no settings of the project. |
| `fluxpinel` | The interpreter (`fluxpinel app.rb`) and the subcommands below. |
| `xpin` | A short name for `fluxpinel`. |

| Subcommand | Function |
|---|---|
| `xpin init` | Write a `spin.toml` for the project, with the settings as comments. |
| `xpin add NAME` | Add a package to the project (`--path DIR`, `--git URL`, `--version C`). |
| `xpin bundle` | Write the file of the groups of the `Gemfile` that `Bundler.require` reads. |
| `xpin build` | Build the native part that the settings name. |
| `xpin run [NAME] [-- ARGS]` | Run the program `bin/NAME.rb` the fastest way that is ready. |
| `xpin check` | Show the step of the project and what stops the next one. |
| `xpin status` | Show the progress of a build in the background. |
| `xpin console [-- ARGS]` | Open IRB with the native part loaded. `ARGS` are options of IRB. |
| `xpin doctor` | Check the C compiler and the files that a build needs. |
| `xpin compile [--select] [--with-irb] FILE [-o OUT]` | Make one binary from a Ruby file. It needs no `spin.toml`. |

`xpin compile` gives the file to spinel first. A program that spinel
compiles is a binary of spinel, with no interpreter. When spinel refuses a
place of the program, the binary is the interpreter with the files of the
program inside. The command finds the gems of RubyGems that the program
requires, and the binary has their files:

```console
$ xpin compile bin/calc.rb -o calc
xpin: lib/formula.rb:2: eval is not supported
xpin: spinel does not compile that place, so the interpreter goes in the binary
xpin: built calc with the interpreter in 27.4 s
$ ./calc Ruby "1 + 2"
```

The binary takes no option of `ruby`: each argument goes to `ARGV`. It
reads no file of the program and no file of Fluxpinel when it runs, so a
copy of the binary runs in each directory. The interpreter runs all of
the program in such a binary.

With `--select`, the interpreter runs only the places that spinel
refuses, and spinel compiles the rest of the program. The command tells
each such place:

```console
$ xpin compile --select bin/plug.rb -o plug
xpin: bin/plug.rb:12: the interpreter runs the load
xpin: lib/deep.rb:4: the interpreter runs the load
xpin: built plug with the interpreter for those 2 places in 29.3 s
```

- The option has a rule for these kinds of place:
  - a `load` of a path that the program makes when it runs
  - a `define_method` that spinel refuses, such as one with a name that
    the program makes when it runs
  - a call on `singleton_class`
  - an `include` or a `prepend` in a method body, of a module that the
    program gives when it runs
  - an `ERB.new(...).result(binding)`: the compiled part makes the Ruby
    source of the template, and the interpreter runs it
    ([docs/app_guide.md](docs/app_guide.md), section 3.15)
- The interpreter alone has a method that such a `define_method` or
  such a module gives. Code that the interpreter runs calls the method.
  The compiled part does not see it, and the command tells that limit
  on the line of the place. A call there of a method that the class has
  too runs the method of the class, with no error.
- For a program with any other refused place, the command tells the
  reason. The binary is then the one of a compile with no `--select`.
- A file that the interpreter runs reads the constants of the program
  and calls the methods of its top level. For the constants, the
  command adds a call of `Fluxpinel.constant` after each assignment of a
  constant.
- The native part of the binary has the Integer of the interpreter
  (`--int-overflow promote` of spinel). When spinel compiles all of the
  program with that option, the binary is one of spinel, with no
  interpreter.
- `--ext-class A,B` is an option for a program that has no choice with
  `--select` alone. The interpreter calls the methods of the native part
  through a table, and the table has all classes of the program. spinel
  then also compiles the public methods that the program does not call,
  and it can refuse one of them. The option gives the table the named
  classes only.
  - The command tells names to give in one case. The choice has places
    for the interpreter before the refusal, and spinel compiles the
    program with the classes around those places.
  - With the option, the code that the interpreter runs calls no method
    of another class of the native part. Such a call fails when the
    binary runs, and `respond_to?` answers false for such a method.
- `--rewritten DIR` keeps the files that spinel compiled in the new
  directory `DIR`.
- `--dry-run` tells the same lines on stdout and makes no binary. It
  takes about a second.
- `docs/design.md`, section 3.3.22, has the way of the choice and its
  limits.
- [docs/app_guide.md](docs/app_guide.md) tells how to write an app so
  that the interpreter runs a small part of it.
- [docs/targets.md](docs/targets.md) has the results and the numbers
  of the target apps.
- [docs/work_items.md](docs/work_items.md) has the work items and the
  points to decide later.

`--with-irb` puts IRB in the binary with the interpreter. The binary runs
the program as before. With `--irb` as its first argument, it loads the
program and opens IRB, as `irb -r ./bin/calc.rb` does:

```console
$ xpin compile --with-irb bin/calc.rb -o calc
$ ./calc --irb
irb(main):001> Formula.value("6 * 7")
=> 42
```

- The files of IRB are in the binary, so a copy of the binary opens IRB
  on a machine with no Ruby.
- The arguments after `--irb` are options of IRB.
- The binary is about 3.5 MB larger.
- A binary with the interpreter links libssl, libcrypto, libffi, libz
  and libzstd as shared libraries, with or without IRB.
- The option takes a program that spinel refuses. For a program that
  spinel compiles, the command fails: such a binary has no interpreter.

Fluxpinel has no RubyGems and no Bundler of its own: CRuby installs the
gems, `bundler/setup` reads their lock, and `Bundler.require` reads a file
that CRuby's Bundler makes of the `Gemfile`. A library comes as a package of
spin, so that one line of `spin.toml` serves the interpreter and the
native code.

## What you get

- **Plugins and scripts.** The binary loads a Ruby file at run time. You
  change a plugin, and you do not compile again.
- **Two-way calls.** Compiled code calls the script, and the script calls
  compiled code. A value crosses as it is, with no copy and no conversion.
- **The compiled classes, by name.** A script calls the methods of a
  compiled object, passes a block to them, and makes an object with
  `new`.
- **A console in the running program.** `--irb-port` opens IRB on a telnet
  connection to the running program. A line of the session uses the live
  objects and calls the compiled methods.
- **One heap.** The script uses the live objects of the program. One
  garbage collector sees all of them.
- **The same semantics.** Both sides use one runtime. Where Fluxpinel calls
  the runtime function of a builtin method, the method gives the same
  result on both sides. Fluxpinel writes some builtin methods itself, and
  the oracle compares them (see below).
- **One source, two ways to run it.** A server that is written in the
  Ruby that spinel compiles runs in the interpreter while you develop it,
  with no compile. For deployment, spinel compiles it, and the interpreter
  stays in the binary for the code that is Ruby at run time, such as the
  pages. See [docs/design.md](docs/design.md), section 5.4.

## An example of step 3

[examples/logq](examples/logq) is an access log analyzer. Spinel compiles
the heavy part of the tool, and a user writes the questions in Ruby. The
executable of `xpin build --executables` reads them at run time:

```sh
build/xpin/bin/logq access.log queries/errors.rb
```

```ruby
# queries/errors.rb: a user writes this file, and the interpreter runs it.
report "slow 5xx" do
  where_status(500..599).slower_than(1.0).top(5, by: :duration)
end

report "POST by path" do
  where_verb("POST").count_by_path
end
```

No class defines `where_status` or `count_by_path`. The DSL, also a file
that the interpreter runs, reads the name in `method_missing` and adds the
method with `define_method` on its first call:

```ruby
# dsl.rb: the interpreter runs this file.
class Query
  def initialize(sel) = @sel = sel

  def method_missing(name, *args)
    case name
    when /\Awhere_(\w+)\z/
      field = $1
      self.class.define_method(name) { |cond| Query.new(Logq.where(@sel, field, cond)) }
    when /\Acount_by_(\w+)\z/
      field = $1
      self.class.define_method(name) { Logq.count_by(@sel, field) }
    else
      return super
    end
    send(name, *args)
  end
end
```

`Logq.where` and `Logq.count_by` are compiled methods. Each step of a
query calls one of them, and the loop over the rows runs in compiled code:

```ruby
# lib/logq.rb: spinel compiles this file.
module Logq
  #: (Array[Integer], String, untyped) -> Array[Integer]
  def self.where(sel, field, cond)
    out = []
    case field
    when "status" then sel.each { |i| out << i if cond === TABLE.statuses[i] }
    # ...
    end
    out
  end
end
```

On a log of one million lines, logq runs `errors.rb` in about 1.4 seconds.
The same files take about 2.5 seconds in CRuby 4.0.10, and about 2.3
seconds with YJIT. Each file is plain Ruby, with no API of Fluxpinel.
Spinel alone refuses `define_method` with a name that the program makes
at run time.

## How it works

Spinel compiles the native part of the program (the kernel) to C. The
build puts the kernel and the interpreter into one C translation unit
(TU). There is no load of native code at run time: `xpin build` makes a
binary of its own for the project, and `xpin run` starts that binary.

```
+-------------------------- one TU, one binary --------------------------+
|                                                                        |
|  kernel.c (spinel output)         Fluxpinel (tree-walking interpreter) |
|    Logq.main  ---- Fluxpinel.load / .call / .eval ---->  query.rb      |
|    Logq.where <-------------- entries --------------  Logq.where(...)  |
|                                                                        |
|  spinel runtime: values, heap, GC, exceptions, builtin methods         |
+------------------------------------------------------------------------+
```

- The kernel declares the API of Fluxpinel in `kernel/fluxpinel.rb`.
- Spinel exports the entries that you name (`--ext-entry`). A script calls
  them as module methods.
- Spinel exports the public methods of the classes by name
  (`--ext-class`). A script calls a method of a compiled object, with a
  block too, and `new` of a compiled class.
- An exception crosses the boundary in both directions. A `rescue` on one
  side catches a raise on the other side. A `break` and a `throw` in a
  block of the script leave the compiled method that called the block.

See [docs/design.md](docs/design.md), section 3.6, for the details.

## What it can and cannot do

Fluxpinel can:

- load a script or a plugin, and call its methods (`Fluxpinel.load`,
  `Fluxpinel.call`)
- evaluate a String at the top level (`Fluxpinel.eval`)
- call the exported entries of the kernel, and use its objects and classes
- call the public methods of a compiled object by name, pass a block to
  them, and make an object with `new`
- open IRB in the running program, on the terminal or on a telnet
  connection (`--irb`, `--irb-port`)

Fluxpinel cannot yet:

- see the locals of a compiled method (`eval` with a binding)
- take a call that the compiled code cannot resolve (dynamic dispatch)
- see a global variable that compiled code assigns (a special global of
  the runtime, such as `$LOAD_PATH`, is the same on the two sides)
- see a constant of compiled code that is not a class or a module,
  unless the compiled code gives it with `Fluxpinel.constant`
  (`xpin compile --select` adds that call)
- replace a method of a compiled class, or a builtin method (`String#upcase`,
  `Kernel#format`), in a program with compiled code: the definition raises
  `NotImplementedError`
- trace compiled code: a `TracePoint` gets no event for a method or a
  block of compiled code, or of a library of the build
- run as fast as CRuby: the interpreter is for the flexible parts of a
  program, and the native part is for its hot paths

The first two gaps in the list need a change to spinel. See
[docs/design.md](docs/design.md), section 5.

## An oracle for spinel

Fluxpinel also checks spinel. It runs a program with no type inference and
no optimization, on the same runtime as the compiled output. The oracle runs
each test of spinel three ways (CRuby, Fluxpinel and AOT) and compares the
output:

| CRuby vs Fluxpinel | Fluxpinel vs AOT | Probable cause |
|---|---|---|
| same | same | no defect |
| same | differ | spinel analysis or codegen |
| differ | same | spinel runtime builtin |
| differ | differ | Fluxpinel, or more than one cause |

The oracle also keeps the promise of "the same semantics" above. See
[docs/design.md](docs/design.md), section 4.

## The interpreter

The interpreter runs a Ruby script as the `ruby` command does. The
arguments after the script go to `ARGV`:

```sh
build/fluxpinel script.rb arg1 arg2
build/fluxpinel -Ilib -rmylib -e 'p MyLib.answer'
echo 'p 1 + 2' | build/fluxpinel
build/fluxpinel -v
```

- The runtime of spinel runs inside. A builtin method calls the runtime
  function of spinel where one exists.
- A plain String literal is frozen, as in the code that spinel compiles.
  A change of such a String raises a FrozenError. Two literals of the same
  text are one object. A file with a `# frozen_string_literal: false`
  comment keeps mutable literals, as in `ruby`. spinel ignores the
  comment. `--disable=frozen-string-literal` gives the mutable literals of
  `ruby` to each file with no comment.
- An Integer that overflows becomes a Bignum, as in CRuby (the promote
  mode of spinel). `make INT_OVERFLOW=RAISE` builds an interpreter that
  raises a RangeError on an overflow. A host build (`make host`) has the
  promote mode by default too. Its mode is `HOST_INT_OVERFLOW`, for
  Fluxpinel and the kernel together.
- [optcarrot](https://github.com/mame/optcarrot), an NES emulator and a
  common benchmark of Ruby, runs. `make optcarrot` runs it under CRuby and
  Fluxpinel, and compares the checksums. On 180 frames, Fluxpinel runs at
  about 10 fps, and CRuby 4.0.9 at about 55 fps.

The command line takes a part of the options of `ruby`:

- `-e`, `-c`, `-I`, `-r`, `-v`, `-w`, `-W`, `-h` and `--version`
- `--irb`, for IRB; the arguments after it are the options of IRB
- `--irb-port PORT`, for IRB on a telnet connection to the running program
- `--console`, for a console on stdin
- `--enable=list` and `--disable=list` (or `--enable-name`), for the
  features `gems` (`Gem` and `RbConfig` before the program; a `require` of
  `rubygems` or `rbconfig` defines them when they are off) and
  `frozen_string_literal`, which are on by default; the other features of
  `ruby` are accepted and change nothing, as Fluxpinel has none of them

With no script and no `-e`, Fluxpinel reads the program from stdin. `-v`
prints the version of Fluxpinel (one integer in `VERSION`), the commit of
spinel and the version of Ruby that spinel gives.

`require "name"` looks for `name.rb` in each directory of `$LOAD_PATH`
(`-I`, then `RUBYLIB`, then the libraries of the build, or a change of
the program), then in the packages of spinel.

The packages `racc` and `sqlite3` of spinel compile a C extension, which
Fluxpinel does not load: the require of the extension is a LoadError.
`require "racc/parser"` then runs the parser of racc in Ruby, and
`require "sqlite3"` fails.

These libraries give different results in the interpreter and in
compiled code. The interpreter has features that the package lacks.
Compiled code raises `NotImplementedError` for such a feature.

- `erb`: the interpreter runs any Ruby code in a tag, and has
  `def_method`, `def_module`, `def_class` and `ERB::DefMethod`. The only
  Ruby code that compiled code runs in a tag is a name (`<%= name %>`),
  with `result_with_hash`. Compiled code raises `NoMethodError` for
  `def_method`, `def_module`, `def_class` and `def_erb_method`. The two
  have the `trim_mode` values nil and `"-"` only.
- `yaml` (`psych`): the interpreter loads and dumps values that need a
  tag, such as an object of the program, a Regexp or a Range. Compiled
  code does not. It loads a Time and a Date, and does not dump them.
- `random/formatter`: the interpreter has `Random.is_a?(Random::Formatter)`,
  a call on a value that is `Random` or another generator, and a method
  the program adds to the module, called on `Random`. Compiled code
  answers false to the first and does not run the other two.

`xpin compile` does not tell this difference. This is a defect of
Fluxpinel. [docs/work_items.md](docs/work_items.md), section 7, tells
what is not decided.

A name that none of them has is the file of a gem of RubyGems.
`GEM_HOME` and `GEM_PATH` name the directories of the gems. With
neither, the `ruby` of `PATH` tells its directories. Fluxpinel takes the
newest version that has the file, and adds its lib directory to
`$LOAD_PATH`. It does not load the C extension of a gem: the require of
the extension is a LoadError, and the Ruby files of the gem load.
`--disable=gems` turns the gems off.
`Gem.find_files` lists the files of `$LOAD_PATH` and of each version of
the gems in the same directories.
`Gem.loaded_specs` has a gem for each directory of `$LOAD_PATH` that
lies under a gem directory, and after `bundler/setup` each installed gem
of the lock. The specification of a `path:` or `git:` gem has the name
and the version of the lock and `lib` as the require path. Another
specification has the name, the version, the gem directory, the require
paths and the platform, from the gemspec, which is not run.

After `require "bundler/setup"` (or `-rbundler/setup`), Fluxpinel takes
the versions that `Gemfile.lock` names, and no gem that is not in the
lock. `BUNDLE_GEMFILE` names the Gemfile. Without it, Fluxpinel takes the
first `gems.rb` or `Gemfile` from the current directory upward.
`BUNDLE_LOCKFILE` names another lock. A program that does not require
`bundler/setup` gets the newest versions, also with a lock beside it.

- CRuby's Bundler writes the lock and installs the gems. Fluxpinel looks
  in `GEM_HOME` and `GEM_PATH`, and does not read `.bundle/config` or
  `BUNDLE_PATH`. For gems in `vendor/bundle`, set `GEM_PATH` to
  `$PWD/vendor/bundle/ruby/VERSION`, where VERSION is the
  `RbConfig::CONFIG["ruby_version"]` of the CRuby that installed them
  (`4.0.0` for CRuby 4.0.10).
- The lock does not tell which gems the machine needs, so a gem that is
  not installed is no error of `bundler/setup`. Fluxpinel takes no other
  version of it, and the LoadError of a later `require` names it.
- A library that Fluxpinel has itself (`json`, `date`, `bigdecimal`,
  `prism`, ...) comes before the gem, so the version in the lock is not
  the one that runs.
- The lib directory of a gem joins `$LOAD_PATH` at the first `require` of
  the gem. A file that two gems of the lock have comes from the first of
  them in the lock, or from the one that is on `$LOAD_PATH` already.
  Bundler orders the gems by their needs, and can take the other one.
- A build for this platform comes before the plain gem. Of two installed
  builds that run here, the first one of the lock is taken. With `ruby` as
  the only platform of the lock, an installed build that the lock does not
  name is not found.
- Fluxpinel does not read the gemspec of a `path:` or `git:` gem. It finds
  the gemspec by its file name, `NAME.gemspec`, and the gem loads from the
  `lib` beside it alone. A gem whose gemspec has another file name is not
  found.
- A gem in a folder with a newline in its path is not found.
- A gem that the program required before `bundler/setup` stays in use at
  its version, where Bundler raises.
- `Gem.loaded_specs` differs from CRuby: a gem that another gem needs is
  listed when a require takes it, and CRuby lists it with the other gem.
  The gems that CRuby has at the start are not listed. `metadata` is an empty Hash. A gem directory on
  `$LOAD_PATH` counts also with `-I`, and a gem leaves the Hash when its
  directory leaves `$LOAD_PATH`. A Hash that the program holds changes at
  the next call of `Gem.loaded_specs`, not at the `require`. With
  `BUNDLE_WITHOUT` or `BUNDLE_ONLY` set, a gem of the lock is listed when
  a require takes it. A gemspec that cannot be read is left
  out, where CRuby raises. A binary of `xpin compile` has no gem in it.
- `gem "name"` raises for a gem of the lock that the program has not
  required yet, as it does with no lock.
- A `git:` source with `sparse_checkout:` and a gem with a content
  address in the lock are not found, and
  `BUNDLE_FORCE_RUBY_PLATFORM` is not read.
- The methods of Bundler other than `Bundler.require` are not there, with
  `Bundler.setup` and its groups: a call raises a NoMethodError that says
  so. `require "bundler"` is a LoadError.
- `bundler/setup` changes nothing when it finds no Gemfile, or when the
  lock is not there: the one that `BUNDLE_LOCKFILE` names, or without
  that variable the one beside the Gemfile.
- `xpin compile` does not read the lock, and takes the newest versions. It
  prints a line that says so for a program that requires `bundler/setup`
  where there is a lock. In the binary, `bundler/setup` does nothing.

`Bundler.require` loads the gems of the groups that you name (`:default`
with none), after `require "bundler/setup"`. Fluxpinel does not evaluate
the `Gemfile`. Run `xpin bundle` after `bundle install`, and again when the
`Gemfile` changes:

```console
$ bundle install
$ xpin bundle
/home/me/app/.bundle/spinel.require
$ fluxpinel -e 'require "bundler/setup"; Bundler.require(:default)'
```

`xpin bundle` runs the `ruby` of `PATH`, which must be CRuby. CRuby's
Bundler reads the `Gemfile`, and the command writes the name, the groups
and the `require:` of each gem to `.bundle/spinel.require` beside it. The
versions come from the lock. Without that file, with a file that was made
from another Gemfile, or with a `Gemfile` that is newer than the file,
`Bundler.require` raises and says to run `xpin bundle`.

A gem with a C extension does not load. When another gem needs it by name
and a gem in Ruby can take its place, use a second Gemfile
(`BUNDLE_GEMFILE`) that has that name as a `path:` gem with an empty `lib/`,
whose gemspec depends on the gem in Ruby.

The differences from CRuby's Bundler:

- The list is that of the time of `xpin bundle`. A gem that `platforms:`
  or `install_if` leaves out there is not in the file.
- `xpin bundle` stops, and writes no file, at a form whose gems can change
  while the `Gemfile` does not: a call of `gemspec`, `eval_gemfile` or
  Bundler's `env`, and a gem that an environment variable decides. A
  variable decides a gem when it is read in the condition of a branch or a
  block with the `gem` call, in a condition ahead of the gem that leaves
  with `return`, `next` or `break`, or in the name or the `group:`,
  `platforms:`, `install_if:` or `require:` of the gem. A version or a
  `path:` from `ENV` does not stop it. An old file that cannot be removed
  stays; the command says so, and the file has to be deleted by hand.
- The check of the `Gemfile` is not complete. A value that comes from
  `ENV` through a method or a Hash, for example, and a branch on
  `RUBY_ENGINE`, which is `"ruby"` in `xpin bundle`, or on a file or a
  command, are not found. Run `xpin bundle` again when the outcome
  changes.
- `xpin bundle` needs the gem prism in the `ruby` of `PATH`, which CRuby
  installs with itself.
- A `Gemfile` put back with an older time, as `cp -p` or `tar` do, is not
  seen as changed.
- The file has no mark of an optional group, so a named optional group
  loads without `BUNDLE_WITH`.
- `BUNDLE_WITHOUT`, `BUNDLE_ONLY`, `BUNDLE_WITH` and `.bundle/config` are
  not read. A named group that `bundle install` left out raises
  `Bundler::GemNotFound`.
- `.bundle/` is that beside the `Gemfile`, also with `BUNDLE_APP_CONFIG`.
  Two Gemfiles of one folder share the file, so run `xpin bundle` again
  after a change of `BUNDLE_GEMFILE`.
- A gem of a named group that the lock does not have raises
  `Bundler::GemNotFound`, and `Bundler.require` raises with no lock.
- A gem of a named group that the lock has and that is not installed
  raises `Bundler::GemNotFound` at `Bundler.require`, not at
  `bundler/setup`.
- A path or git gem loads from its `lib/` alone. For a gem with no `lib/`
  whose gemspec names other require paths, `Bundler.require` raises
  `Bundler::GemRequireError`.
- `Bundler.require` answers the names of the gems.
- A binary of `xpin compile` has no `Bundler.require`: the call raises a
  NoMethodError that names it.

The libraries `irb`, `reline`, `prism`, `rdoc` and `did_you_mean` are
pure Ruby, and Fluxpinel runs them. The file `IRB_LIBS` names the version
of each. The build has a copy of each at that version, and every program
has their lib directories at the end of `$LOAD_PATH`. `require "reline"`
works with no `RUBYLIB`, as under CRuby. For these libraries Fluxpinel
reads no file of a CRuby. Name other copies with `-I` or `RUBYLIB`, which
come first.

`--irb` runs the IRB of these libraries. An error of a session has its
`Did you mean?` line. A host program with `KERNEL_MAIN` opens IRB with
`--irb` as its first argument, with the program loaded but not run.

`--irb` needs irb 1.18 or later, which parses with prism. When `-I` or
`RUBYLIB` names an older irb, `--irb` names the libraries and exits with
status 1.

`--irb-port PORT` listens on `127.0.0.1:PORT` before the program runs. A
host program with `KERNEL_MAIN` takes the two arguments at any place
before a `--`, and its entry gets the others.
`telnet localhost PORT` then opens IRB in the running program, with the
line editor of Reline on the terminal of the client
(`lib/fluxpinel/remote_irb.rb`). One session runs at a time. `exit` ends
the session and not the program, as the command of IRB and as Ruby code
(`exit if done`). The output
of the thread of the session goes to the client, and the other threads of
the program keep theirs: a thread with a value in `Thread.current[:fluxpinel_stdout]`
or `[:fluxpinel_stderr]` writes `$stdout` and `$stderr` there. This needs a
Reline that runs on a socket (`Reline.io_gate=` and `Reline::Telnet`); name its lib directory
with `-I`, `RUBYLIB` or `make GEM_DIRS_FIRST=DIR`.

`RUBY_ENGINE` is `"spinel"`, and `RUBY_VERSION` is the version that spinel
gives. Thus a branch on `RUBY_ENGINE == "spinel"` goes the same way in
Fluxpinel and in AOT code. `RUBY_DESCRIPTION` is the line that `-v`
prints. `RbConfig.ruby` is the real path of the running binary, so a
program that starts `RbConfig.ruby` to run Ruby runs Fluxpinel; the
directories of `RbConfig::CONFIG` stay the conventional ones of spinel.

The walker keeps a side table next to the nodes of prism, for the caches
of each call and each instance variable. See
[docs/side-table.md](docs/side-table.md).

## The name

The name joins "flux" and "spinel". "Flux" means a flow and a change.
Fluxpinel adds a flow to a compiled spinel program, so that the program
can change while it runs.

## Build from a checkout

This section is for work on Fluxpinel itself. Fluxpinel is the directory
`fluxpinel` of the repository of spinel. Run the commands of this section
in that directory. A build from a checkout needs git, a C compiler, libffi
and Ruby for the build tools. `make deps` builds the spinel of the
repository in place. On macOS, the SDK provides libffi and OpenSSL comes
from Homebrew (`brew install openssl`); the Makefile finds Homebrew kegs
(including libffi, if installed) there.

`make deps` then runs `make libs`. `make libs` fetches the libraries of
`--irb` into `deps/libs`:

- It fetches irb, reline, rdoc and did_you_mean from rubygems.org, at the
  versions of `IRB_LIBS`. It stops when the SHA-256 of a file is not the
  one of `IRB_LIBS`.
- It copies the Ruby library of prism from the spinel checkout, so the
  Ruby library and the C library of prism are one version.
- It applies `patches/prism_ffi.patch` to the copy. The Ruby library then
  reads the C functions of prism from the Fluxpinel binary, and needs no
  shared library.

When the spinel of the repository is built, run `make libs` in place of
`make deps`. When `make` prints a warning of `gem_dirs.rb`, run
`make libs` and then `make` again.

`make gems` installs the gems of the `Gemfile` into the Ruby that runs
`make`. It needs Bundler. Only `make test` needs them: `test/m3/ffi_gem.rb`
compares with the ffi gem under CRuby.

```sh
cd fluxpinel
make deps
make gems
make
build/fluxpinel program.rb
make test
make optcarrot
```

`make install PREFIX=dir` builds for `dir` and puts the commands and their
files there. The install does not read the checkout after that.

```sh
make install PREFIX=$HOME/.local/fluxpinel
$HOME/.local/fluxpinel/bin/ruby program.rb
```

- `dir/bin` has `fluxpinel`, `xpin`, `ruby` and `irb`.
- `dir/lib/fluxpinel` has the Ruby files of Fluxpinel, of spinel and of
  IRB, and the files that `xpin build` needs.
- The binary holds the path `dir`. Do not move the directory after the
  install.

`make test-install` installs into `build/install/prefix` and checks the
result.

`make dist` writes the source archive `build/dist/fluxpinel-VERSION.tar.gz`.
The archive holds the source of spinel at the commit of the checkout and
the libraries of IRB. A machine with a C compiler, `make` and libffi installs from it. The
build needs no git, no other Ruby and no network.

```sh
tar -xzf fluxpinel-1.tar.gz
cd fluxpinel-1
make install PREFIX=$HOME/.local/fluxpinel
```

`make test-dist` makes the archive and checks an install from it.

To build on another spinel checkout, set `SPINEL` in `config.mk`. Git does
not track `config.mk`.

```make
SPINEL = $(HOME)/src/spinel
```

`make test` runs each program in `test/m2` and `test/m3` under CRuby and
Fluxpinel, and compares stdout and the exit status. It also runs each
input in `test/console` through the console of both, and the cases of the
command line in `test/cli/cases.rb`. Last, it runs each session in
`test/irb` under CRuby and under `fluxpinel --irb`, with the same files of
IRB on the two sides, and compares the output. It also types into
`fluxpinel --irb` on a pseudo terminal (`test/irb_tty.rb`).

`build/fluxpinel --console` reads Ruby from stdin, one line at a time, as
irb does. A host program gives the same console to a socket with
`Fluxpinel.session` and `Fluxpinel.feed`.

```sh
make host KERNEL=app.rb KERNEL_ENTRIES=App.add,App.greet
make test-host
make oracle
```

- `make host` builds `build/host/fluxpinel`: Fluxpinel and a kernel in one
  binary. `HOST` sets the directory and `HOST_NAME` the name of the
  binary. With `KERNEL_MAIN=App.main`, the binary takes no script and
  calls `App.main` with `ARGV`. See [examples/calc](examples/calc), the
  smallest one, and [examples/textkit](examples/textkit).
  With `KERNEL_PROGRAM=1`, the kernel is the whole program. The binary
  runs the top level of the kernel with `ARGV` and takes no script.
  In that form, the body of a top-level `if __FILE__ == $0` statement
  does not run, and `$0` is the empty String.
  `KERNEL_FLAGS` passes more flags to spinel for the kernel, such as the
  flags that `spin flags` prints for a spin project. `HOST_LIBS` adds
  libraries to the link, such as `-lsqlite3`. `KERNEL_EXT_CLASS` names
  the classes whose methods a script calls by name. It is `all` by
  default. `KERNEL_ENTRIES` is optional: with no entry, a script calls
  the public methods of the kernel by name.
  `EMBED=1` puts the Ruby files of the libraries (`require "json"`) in
  the binary. That binary runs on a machine with no checkout of spinel or
  Fluxpinel. With the default, `EMBED=0`, the binary reads them from the
  checkouts. `EMBED_EXTRA="app=dir"` adds the Ruby files of `dir` under
  `EMBED=1`: the program loads `dir/a.rb` as `/@fluxpinel/app/a.rb`.
- `make test-host` runs the tests on that build, with `test/kernel/app.rb`
  as the kernel. A test that redefines a builtin method is an error there:
  put its name in `test/host_refused.txt`. It also builds a kernel with no entry
  (`test/kernel/bare.rb`) and calls its methods by name.
- `make oracle` runs the oracle on the tests of spinel and writes
  `build/oracle/report.md`.

For the checks during development, see
[docs/development.md](docs/development.md).

## Relation to spinel

Fluxpinel is a directory of the repository of spinel. It links against the
runtime of spinel (`libspinel_rt`) and builds on the spinel of the same
commit. The build of spinel and `make gate` do not read the directory of
Fluxpinel.

The command `spinel` starts the interpreter:

```sh
make fluxpinel               # in the root of the repository
bin/spinel run script.rb arg1 arg2
bin/spinel irb
```

- `make fluxpinel` builds the interpreter and the libraries of `--irb`. It
  puts the link `bin/fluxpinel` beside the compiler.
- `spinel run` takes the command line of the `ruby` command.
- `spinel irb` starts IRB. The arguments are the options of IRB.
- With no `bin/fluxpinel`, the two commands print a line that names
  `make fluxpinel`. The exit status is 4.

## License

Fluxpinel is released under the MIT License. See [LICENSE](LICENSE).
