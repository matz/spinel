# The work items

The work on Fluxpinel makes a Ruby app that a user writes into one
binary. In the binary, the parts that Spinel can compile run as native
code. The interpreter runs the other parts. This page has the work
items that lead to this result, and the points to decide later.
[guidelines/concept.md](guidelines/concept.md) tells what Fluxpinel is
for. The directory [guidelines](guidelines) has the rules for a change.

A checked item is in master.

## 1. The terms

- **Target**: a small real app that measures the progress of the work.
  A target has the form of an app that a user writes. An example is
  `examples/logq`, which aggregates a log of 1 million lines. The work
  makes one target run, then the next. The targets and the measured
  results are in [targets.md](targets.md).
- **A target runs**: the target gives the same result as CRuby in 2
  ways. The first way is a run with the interpreter alone. The second
  way is a run of the binary.
- **A target needs a change**: the work on the target cannot continue
  without the change. Work on an item starts only when a target needs
  it.

## 2. The candidate changes of the compiler and the runtime

A candidate is made only when a target needs it. Each candidate goes to
spinel as a pull request ([design.md](design.md), section 2). All but
`$0` need a talk with Matz first (below). The targets tell when a
candidate is complete. This list has no check boxes.

- The runtime gives a call that the compiled code cannot resolve to the
  interpreter. Such a call is a call of a method that the interpreter
  side defined. This is the central problem for definitions that are
  decided at run time. The compiled code calls a function of the
  runtime (`sp_raise_nomethod`) at the place of the call, so the result
  is a NoMethodError or a NameError.
- The interpreter side calls a compiled method with arguments of a type
  that the compiled callers do not use. The call gives a TypeError.
- The interpreter side reads the global variables of the compiled side.
  It also reads the constants that are not a class and not a module.
- The interpreter side writes to an instance variable that a compiled
  class names. The variable is a field of a C type in the object.
- The compiled code sees an instance variable that the interpreter side
  adds to a compiled object. The places are `dup`, `clone`, `inspect`,
  `instance_variables`, `instance_variable_get` and
  `instance_variable_defined?`. The compiled code reads the table of
  such variables only in an app with a computed
  `instance_variable_set`.
- A method that the interpreter side defines again reaches the compiled
  callers. This change makes the call indirect, so it costs speed. It
  is possible that this change is not made.
- A class of the interpreter side has a compiled class as its
  superclass, and calls the methods that it inherits. An app in the
  form `class App < Framework::Base` in a file that the binary loads is
  an example. `new` and each inherited method raise
  `NotImplementedError`.
- `$0` of an app that is compiled as a library is the name of the app.
  The output has an empty string as `$0`.

All candidates but `$0` can weaken type inference and inlining. Talk to
Matz before the start of such a change. The start point in the compiler
is the option `--defer-refusals`. With `--defer-refusals`, a refused
statement raises `NotImplementedError` at run time. A call of the
interpreter at the same place looks possible.

## 3. A script that the user replaces without a build

- [x] A binary that carries the interpreter reads a file outside the
  binary with a `load` of a path that is decided at run time (#14570).
- [x] The executable of `xpin build --executables` starts in the form
  `./logq access.log queries/errors.rb` (#14584).
- [ ] Decide the convention for the place where the binary looks for a
  script. `__dir__` of an app in an executable is a temporary place
  (below `/@fluxpinel/app`).
- [x] `examples/logq` has an example where a script is the main
  program (#14609).
- [ ] Decide with Matz how `spinel` builds an app that starts in native
  code and calls the interpreter with `Fluxpinel.load` or
  `Fluxpinel.eval` (`examples/textkit` and `examples/calc`). Such an
  app needs the interpreter, also when Spinel can compile all of it.
  The proposal is that `spinel` builds an app with the interpreter when
  the app has a `require` of the API file.

## 4. IRB in the binary

IRB opens at the start of the binary (almost the same as `rails
console`):

- [x] When the binary starts with `--irb`, it loads the app and opens
  IRB instead of the main program of the app.
- [x] For an app with a part that Spinel cannot compile, one command
  makes a binary with IRB (`xpin compile --with-irb hoge.rb`).
- [x] The libraries of IRB are in the binary. IRB opens on a machine
  that has no Ruby.
- [ ] For an app that Spinel can compile as a whole, the same command
  makes a binary with IRB. This needs a change of the compiler
  (`src/`). The output of an app that is compiled as a library does not
  have the statements inside `if __FILE__ == $0`. It runs the other
  top-level statements at initialization. The change adds an option to
  the compiler. The option keeps the statements of the main program as
  a function that the binary can call later.
- [ ] An app that `spinel` refuses with `--ext-class all` becomes a
  binary with IRB. `--ext-class all` makes, for all classes, the list
  of the methods that the interpreter can call. `spinel` can refuse an
  app with `--ext-class all` that it compiles with no option. The
  change removes the refused methods from the list and continues the
  build. A build with `xpin compile --select` uses the same list, so it
  gets the same refusal.

IRB connects from outside to a process that runs:

- [x] When the binary starts with `--irb-port PORT`, IRB opens on a
  telnet connection while the app runs. IRB sees the same heap of the
  same process as the app. This needs the Reline of the branch of
  ruby/reline#932.
- [ ] ruby/reline#932 is merged and a release of Reline has it. The
  change lets Reline run the line editor on a socket that is not a
  terminal.
- [ ] Fluxpinel uses the released Reline. `GEM_DIRS_FIRST` then goes
  from `development.md`, and `make test` runs the case of `--irb-port`
  with no setting.
- [ ] ruby/irb#1272 is merged and a release of IRB has it. Then remove
  `lib/fluxpinel/irb_ri_guard.rb`, which rescues the LoadError of the
  ri driver for IRB.

IRB opens at the place where the app calls `binding.irb`:

- [ ] `binding.irb` sees the local variables of the place of the call.
  The precondition is that the build can give a call of `eval` to the
  interpreter together with the local variables. Implement this when a
  target needs it.

## 5. The same behavior in the two parts

- [x] In one binary, the interpreter and the native part use the same
  mode for integer overflow (`make host`).
- [x] **Frozen string literals**: the interpreter freezes a string
  literal (`<<` on a frozen string gives a FrozenError). Literals with
  the same text are one String (#14460).
- **Integer overflow** (decided, no check box): the default of the
  interpreter alone stays promote (an Integer that overflows becomes a
  Bignum). The default of `spinel` is raise. But an interpreter with
  raise differs more from Spinel than an interpreter with promote. In
  the tests of Spinel, 5 tests disagree only with promote, and 218
  tests disagree only with raise. A build with raise of a binary that
  carries the interpreter makes the Integer arguments a narrow type.
  Then more calls from the interpreter side give a TypeError. `spinel`
  with raise makes a Bignum only where its analysis sees that the value
  becomes large (`10 ** 30`). The interpreter has no analysis, so it
  cannot use the same condition. Ask Matz how to align this when a
  target shows a difference.
- **Builtin methods with no function in the runtime** (only the methods
  where a target shows a difference, no check box): for 249 rows of the
  builtin method table of Spinel (`bop_rows[]`), the compiler writes C
  code directly at the place of the call (`Array#any?` is an example;
  counted on 2026-12-17 at d0fb732e8c). The runtime has no function to
  call. Thus the interpreter has the same methods written by hand, and
  these do not follow the changes of Spinel. The procedure is:
  - Move a row that takes no block (242 of the 249 rows) to a row that
    calls one function of the runtime. Make the function `static
    inline`, so that the speed of the compiled code does not change.
  - Do not move a row that always takes a block (7 of the 249 rows, and
    119 of the rows where the table has only the type). The compiler
    writes a loop directly and the interpreter calls its own block, so
    a function of the runtime is not possible. The interpreter keeps
    these methods written by hand.
  - Move only a row where a target shows a difference. Send one row at
    a time as a pull request.
  - For a moved row, the build of Fluxpinel generates the call. Delete
    the method written by hand.
- **A map from the helpers of the runtime to method names** (an open
  question, no check box): some methods written by hand call one
  `sp_poly_*` helper of the runtime. The codegen of Spinel names the
  helper that it emits for each method. The question is whether a
  generator can make the map from that source, as `tools/bop_gen.c`
  does for `bop_rows[]`. A generated map replaces those methods.
- **The rows that the generator skips** (no check box): `tools/bop_gen.c`
  does not expand a row with `$T` or with a result of no single kind
  (`Array#slice!(i, n)` is an example). The methods of such rows have
  no generated wrapper.
- **A reason for each method written by hand** (no check box): most of
  the present methods have no comment that names the reason
  ([guidelines/builtins.md](guidelines/builtins.md), rule 3). With the
  comments, `make census` can list the candidates for spinel.

## 6. Hooks that tell of a wait

The code that the interpreter runs holds one lock. The interpreter must
release the lock while a function of the runtime makes a green thread
wait. Fluxpinel finds these functions with `tools/park_audit.rb` and
keeps the release points by hand. Two hooks in the runtime, one before
a wait and one after it, replace this manual work.

- [ ] Add the hooks to the runtime.
- [ ] Remove the release points that Fluxpinel keeps by hand, and the
  audit script.

## 7. The points to decide later

hasumikin decides a point when a target needs it. The exception is the
names and the forms that the users of `spinel` see. Decide these with
Matz. This list has no check boxes.

- **The place in `spin.toml` for IRB in the binary** (with Matz): an
  app that depends on a package such as SQLite builds as a `spin`
  project. The IRB setting does not pass to a project that depends on
  the app. The candidate places are `[package]`, which has `allocator`
  with the same property, and a new section.
- **The new name of the API** (with Matz): `Fluxpinel` in
  `Fluxpinel.load` is a temporary name.
- **The place of the declaration of the native part**: the declaration
  is not necessary when the build finds the parts that it can compile.
  If a declaration stays necessary, decide the section of `spin.toml`
  and the name of the setting with Matz.
- **A `require` of a path that is decided at run time**: `require
  ARGV[0]` is an example. The question is whether the build handles
  such an app the same as an app that `spinel` refuses. `spinel`
  compiles such a `require`, and a binary with no interpreter gives a
  LoadError at run time.
- **A class that an `autoload` loads from a path made at run time**:
  the interpreter loads a file that a gem gives to `autoload` with a
  path that it makes at run time. If the file defines constants with
  values such as a Regexp or a String, the native part reads the
  constants from the interpreter (the unicode-emoji gem is an example).
  If the file defines a class or a module, the native part cannot use
  the class. The build finds such a read and makes a binary where the
  interpreter runs the whole app. The result is correct, and the speed
  is the speed of the interpreter. There are 2 candidate fixes. In the
  first, the build resolves the path of the `autoload` at build time
  and compiles the file to native code. In the second, the native part
  calls the methods of a class of the interpreter (a change of the
  runtime).
- **A package of Spinel that refuses at run time**: some packages of
  Spinel have only a part of the features of a gem. They refuse the
  other features at run time with `NotImplementedError`
  (`ERB#result_with_hash` of `packages/erb` expands only the tags of
  the form `<%= name %>`). `spinel` does not refuse at build time. Thus
  the build makes a binary with no interpreter, and the binary stops at
  run time. A run with the interpreter alone works, because it reads
  the gem. Decide with Matz how the build learns that such a call must
  go to the interpreter.
- **The differences of IRB from the IRB of CRuby**: the sessions of
  `test/irb` leave out 3 differences.
  - A backtrace has no line for the methods that CRuby calls inside a
    builtin method.
  - An error in the input of IRB has no mark under its source. The IRB
    of CRuby keeps the lines of its input with
    `RubyVM.keep_script_lines`. Fluxpinel has no RubyVM, and marks an
    error in a file only.
  - `10 ** 30` is a RangeError in the IRB of a binary that is built in
    raise mode (`HOST_INT_OVERFLOW=RAISE`).
- **The listener for a connection from outside**: the connection has no
  authentication, so the listener accepts connections only from the
  same machine. The open point is whether a UNIX domain socket is added
  to `127.0.0.1`.
