# The work items

The work on Fluxpinel makes a Ruby app that a user writes into one
binary. In the binary, the parts that Spinel can compile run as native
code. The interpreter runs the other parts. This page has the work
items that lead to this result, and the points to decide later.
[guidelines/concept.md](guidelines/concept.md) tells what Fluxpinel is
for. The directory [guidelines](guidelines) has the rules for a change.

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

## 2. Fewer builds with no choice

`xpin compile --select` gives the interpreter only the places that
Spinel refuses. When a place has no rule, or its rule leaves it, the
build gets no choice, and the interpreter runs all of the app
([design.md](design.md), section 3.3.22). The goal is a binary in which
native code and the interpreter work together
([guidelines/concept.md](guidelines/concept.md), "The balance"). The work of this section is the main work toward that
goal. This list has no check boxes.

- Remove the reasons for no choice in a target, one at a time. The
  reasons of Spinatra are in [targets.md](targets.md), section 6.3.
- Give the interpreter only the method or the file around a left place.
  The mechanism is not decided
  ([guidelines/select.md](guidelines/select.md), "Not decided").
- For a node that Spinel does not refuse and that gives different
  results in the two parts, make the results the same, or make the
  command print a line ([guidelines/select.md](guidelines/select.md),
  rule 12).

### 2.1 A rule for an ERB that a variable holds

The rule of `ERB.new(...).result(binding)` takes an ERB that the same
expression makes. The rule leaves a `binding` for an ERB in a
parameter or in an instance variable. WEBrick has this form in
`evaluate` of `webrick/httpservlet/erbhandler.rb`, and a cache of
templates has it too. The work waits for matz/spinel#22024, the issue
of the other place in that method ([targets.md](targets.md), section
6.4).

The rewrite, for a receiver `V` that is a local or an instance
variable:

- When `V` is an ERB, the interpreter runs the source of the template,
  as the rule does today. The text gets `V.filename || "(erb)"` and
  `V.lineno` in place of `"(erb)"` and 0.
- When `V` is no ERB, the interpreter runs the text of the call as it
  is.

The note of the command also names a method that gets the `binding`.

The interpreter then calls a compiled `result`, and such a call can
fail. The compiled part has no methods of Binding, and the interpreter
does not find a compiled method that comes from an `alias` or from
`method_missing`. So the rule leaves the place when a file of the
program or of a gem has one of these for the name `result`:

- a `def` of the name with a parameter, also one with a receiver
  (`def obj.result(b)`)
- an `alias` whose new name is the name
- a call with the name as a literal Symbol or String (`define_method`,
  `alias_method`, `def_delegators`)
- a `def method_missing`

For `V.run(binding)`, the rule looks for the two names, as `ERB#run`
calls `result`. A rule reads one file today. This rule also needs the
other files of the program and of the gems.

The tests:

- the file name and the line of an ERB with `filename=` and `lineno=`
- nil in the variable, with `.` and with `&.`
- `V.run(binding)`
- one left place for each form of the condition
- an ERB that a loaded file makes
- a class of a loaded file with its own `result(b)`

## 3. The candidate changes of the compiler and the runtime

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
- The interpreter side writes nil to a String or an object variable
  that a compiled class names. The table of the fields does not tell
  whether the compiled code tests the pointer (matz/spinel#22054). The
  writes with no change of the compiler are in
  [design.md](design.md), section 5.1.
- The compiled code sees an instance variable that the interpreter side
  adds to a compiled object. The places are `dup`, `clone`, `inspect`,
  `instance_variables`, `instance_variable_get` and
  `instance_variable_defined?`. The compiled code reads the table of
  such variables only in an app with a computed
  `instance_variable_set`.
- A method that the interpreter side defines again reaches the compiled
  callers. This change makes the call indirect, so it costs speed.
  [guidelines/boundary.md](guidelines/boundary.md) lists this case
  under "Not decided".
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

## 4. IRB in the binary

`xpin compile --with-irb` makes a binary that opens IRB at its start
(`--irb`), for an app that Spinel refuses. A program whose main is
native also takes `--irb-port PORT`: IRB connects from outside to the
process that runs. These items are open. Start an item when a target
needs it.

- [ ] For an app that Spinel can compile as a whole, the same command
  (`xpin compile --with-irb`) makes a binary with IRB. This needs a
  change of the compiler (`src/`). The output of an app that is compiled
  as a library does not have the statements inside `if __FILE__ == $0`.
  It runs the other top-level statements at initialization. The change
  adds an option to the compiler. The option keeps the statements of
  the main program as a function that the binary can call later.
- [ ] An app that `spinel` refuses with `--ext-class all` becomes a
  binary with IRB. `--ext-class all` makes, for all classes, the list
  of the methods that the interpreter can call. `spinel` can refuse an
  app with `--ext-class all` that it compiles with no option. The
  change removes the refused methods from the list and continues the
  build. A build with `xpin compile --select` uses the same list, so it
  gets the same refusal.
- [ ] ruby/reline#932 is merged and a release of Reline has it. The
  change lets Reline run the line editor on a socket that is not a
  terminal.
- [ ] Fluxpinel uses the released Reline. `GEM_DIRS_FIRST` then goes
  from `development.md`, and `make test` runs the case of `--irb-port`
  with no setting.
- [ ] ruby/irb#1272 is merged and a release of IRB has it. Then remove
  `lib/fluxpinel/irb_ri_guard.rb`, which rescues the LoadError of the
  ri driver for IRB.
- [ ] `binding.irb` sees the local variables of the place of the call.
  The precondition is that the build can give a call of `eval` to the
  interpreter together with the local variables.

## 5. The same behavior in the two parts

- **Integer overflow** (decided, no check box): the interpreter alone
  gives a Bignum when an Integer overflows. The default of `spinel` is
  a RangeError. In one binary, the two parts use the same mode.
  [design.md](design.md), section 4.3, has the details. Ask Matz how to
  align this when a target shows a difference.
- **Builtin methods with no function in the runtime** (only the methods
  where a target shows a difference, no check box): for some rows of
  the builtin method table of Spinel (`bop_rows[]`), the compiler writes
  C code directly at the place of the call (`Array#any?` is an example).
  The runtime has no function to call. Thus the interpreter has the
  same methods written by hand, and these do not follow the changes of
  Spinel. The procedure is:
  - Move a row that takes no block to a row that calls one function of
    the runtime. Make the function `static inline`, so that the speed
    of the compiled code does not change.
  - Do not move a row that always takes a block. The compiler writes a
    loop directly and the interpreter calls its own block, so a
    function of the runtime is not possible. The interpreter keeps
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
- **A package that only the compiled part requires** (no check box):
  the interpreter of a binary does not know the packages that the
  compiled part requires. For a class in C of a package (StringIO,
  StringScanner), code of the interpreter then has the class with no
  methods:
  - `StringIO.new` raises `NotImplementedError`.
  - A call with no block on an instance that the compiled part made
    raises `NoMethodError`.
  - CRuby and the interpreter alone run the two.
  - A `require` of the package in code of the interpreter binds the
    methods, and the two work ([app_guide.md](app_guide.md), section
    3.16). That `require` answers `true`, where CRuby answers `false`.
  - For a package in Ruby (`uri`), each form has limits. `URI.parse`
    works in a loaded file with no `require`. A `require "uri"` there
    makes the interpreter run the source of the package over the
    compiled classes. The methods that write nil to a String variable
    of a URI then raise `TypeError` (`URI.join`, `merge`, `+`).
  - With no `require`, `URI.join` uses only its first argument
    (matz/spinel#22041), and the methods `URI(...)` and `URI.split`
    raise `NoMethodError`.
  - The candidate: the binary loads the copy of the interpreter for
    each package of the compiled part with a class in C. A package
    with C and Ruby (`openssl`, `zlib`) has no test of this. No target
    needs it.
- **A subclass of a class in C of a package, from a loaded file** (no
  check box, the cause is open): a loaded file defines
  `class Sub < StringIO` and gives an instance to a method of the
  compiled part. A call of `read` there raises `NoMethodError`. CRuby
  and the interpreter alone run it. No target needs it.

## 6. Hooks that tell of a wait

The code that the interpreter runs holds one lock. The interpreter must
release the lock while a function of the runtime makes a green thread
wait. Fluxpinel finds these functions with `tools/park_audit.rb` and
keeps the release points by hand. Two hooks in the runtime, one before
a wait and one after it, replace this manual work. Start this work when
a target needs it.

- [ ] Add the hooks to the runtime.
- [ ] Remove the release points that Fluxpinel keeps by hand, and the
  audit script.

## 7. The points to decide later

hasumikin decides a point when a target needs it. The exception is the
names and the forms that the users of `spinel` see. Decide these with
Matz. This list has no check boxes.

- **The convention for the place where the binary looks for a script**:
  `__dir__` of an app in an executable is a temporary place (below
  `/@fluxpinel/app`).
- **How `spinel` builds an app that uses the API** (with Matz): an app
  that starts in native code and calls the interpreter with
  `Fluxpinel.load` or `Fluxpinel.eval` (`examples/textkit` and
  `examples/calc`) needs the interpreter, also when Spinel can compile
  all of it. The proposal is that `spinel` builds an app with the
  interpreter when the app has a `require` of the API file.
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
  if the file defines constants with values such as a Regexp or a
  String, the native part reads the constants from the interpreter. If
  the file defines a class or a module, the native part cannot use the
  class. The build finds such a read and gets no choice. There are 2
  candidate fixes. In the first, the build resolves the path of the
  `autoload` at build time and compiles the file to native code. In the
  second, the native part calls the methods of a class of the
  interpreter (a change of the runtime).
- **A package of Spinel that refuses at run time** (with Matz): some
  packages of Spinel have only a part of the features of a library.
  They refuse the other features at run time with `NotImplementedError`
  (`packages/erb` expands only the tags of the form `<%= name %>`).
  `spinel` does not refuse at build time. Thus the build makes a binary
  with no interpreter, and the binary stops at run time. A feature that
  an added file gives must go to the interpreter. A feature that
  neither the package nor an added file gives has no support
  ([guidelines/libraries.md](guidelines/libraries.md), rule 2). The
  open point is how the build learns of such a call.
- **The time of the C compiler in a build with the interpreter**: the
  build compiles the interpreter and the C of `spinel` as 1 unit, on 1
  core. For Spinatra with the `uri` package, the C compiler takes about
  125 s of the 130 s ([targets.md](targets.md), section 6.2). A trial
  cut that unit in 12 parts with the splitter of Spinel
  (`src/csplit.c`). It compiled the parts at the same time. The
  numbers are from 2027-01-01, with the compiler of 95ba78505b, the
  example of b2b9110840, gcc 15.2.0 and 12 threads:

  | C compile             | Compile and link | Run     |
  |-----------------------|------------------|---------|
  | 1 unit                | about 125 s      | 5.6 s   |
  | 12 parts              | 18 s             | 6.5 s   |
  | 12 parts with `-flto` | 19 s             | 6.1 s   |

  - The run is the user time of 200,000 requests. The output is the
    same in the 3 forms.
  - The trial used a copy of the sources with 2 structs changed. A
    script wrote the sizes of the arrays into the header of the parts.
  - Spinel says that a part cannot inline a function of another part
    (`src/main.c`, the comment of the native step).

  The run is slower with parts. So the proposal is a setting of `xpin`
  for development, and not a new default. The change needs 2 things:
  - The parts do not compile as they are: 33 places of `fluxpinel/src`
    need a change. The places are a `sizeof` of an array with no
    written size, and a struct that is defined in the statement of its
    variable.
  - `xpin` has no way to call the splitter. `spinel` splits only a unit
    that it compiles itself, and `xpin` takes the C of `spinel -c`.

  The open points are the setting of `xpin`, and the way to call the
  splitter.

  A build that compiles the methods with no compiled caller at a lower
  optimization level is not a candidate. A script of the interpreter
  can call a heavy method, and that method must be fast.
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
