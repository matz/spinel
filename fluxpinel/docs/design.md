# Fluxpinel design

This document describes what the implementation of Fluxpinel does. The
name of the file is older than this role. A new rule or a plan does not
go into this document. [guidelines/concept.md](guidelines/concept.md)
tells what Fluxpinel is for, the directory [guidelines](guidelines) has
the rules, and [work_items.md](work_items.md) has the work items. When
this document and the code do not agree, follow procedure 8 of
[guidelines/principles.md](guidelines/principles.md).

## 1. Uses

Fluxpinel adds a dynamic layer to an AOT spinel program. The interpreted code
and the AOT code share one value representation, one heap and one set of
builtin semantics. Thus a value crosses between them by reference.

Fluxpinel serves two uses:

- **Dynamic layer (use 1).** An AOT binary links Fluxpinel. Section 5 gives the
  forms:
  - **Scripts.** The AOT program loads Ruby files at run time: plugins,
    configuration and glue code. A console is the interactive form: a user
    connects over a socket, reads live objects and calls AOT methods.
  - **eval.** AOT code evaluates a Ruby string.
  - **Dynamic dispatch.** A call that AOT code cannot resolve goes to Fluxpinel.
    `define_method` with a computed name is one case. This form is not
    implemented (section 5.3).
- **Oracle (use 2).** Fluxpinel runs a program as a reference. It does no type
  inference and no optimization. A difference between Fluxpinel and the AOT
  binary points to the analysis or the codegen of spinel. The oracle also
  keeps the two sides of use 1 equal: a method gives the same answer in
  Fluxpinel and in AOT code.

The oracle needs no change to spinel, and it gives the walker a test
harness. Use 1 reuses the same walker.

Section 5.4 describes a server as an example of use 1. The framework and
the application of the server are written in the Ruby that spinel
compiles. The same source runs in two settings:

- **Development.** Fluxpinel alone runs the framework and the
  application. A change of a file needs no compile.
- **Deployment.** spinel compiles the framework and the application, and
  Fluxpinel is in the same binary. The interpreter makes the pages from
  the components of the user interface.

## 2. Constraints

- Fluxpinel is a part of the repository of spinel, in the directory
  `fluxpinel`. A change of the compiler (`src/`) or of the runtime
  (`lib/`) that Fluxpinel needs goes to spinel as a pull request. It
  follows the `CONTRIBUTING.md` of spinel. Such a change must not make a
  program with no interpreter slow
  ([guidelines/principles.md](guidelines/principles.md), principle 6, and
  [guidelines/runtime.md](guidelines/runtime.md), rule 9).
- Fluxpinel is a tool for a host. A microcontroller is not a target of the
  design.
- Fluxpinel builds on the spinel of the same commit. The runtime API of
  spinel is internal and changes often, so a change of spinel can break
  Fluxpinel (`docs/development.md`, "When a change of spinel breaks a
  check").
  - `SPINEL` names the spinel checkout. By default, it is the repository
    that holds the directory of Fluxpinel. `make deps` builds it in place.
  - `SPINEL` can name another checkout in `config.mk`.
  - The dynamic layer links the kernel and Fluxpinel with one runtime, so
    both must use the same spinel.
- Fluxpinel links `libspinel_rt` (the C runtime in `spinel/lib/`). Fluxpinel does not
  link the spinel compiler at run time.

## 3. Architecture

```
            +---------------------------+
  .rb  -->  | libprism  (parse)         |
            +---------------------------+
                        |
                        v
            +---------------------------+
            | Fluxpinel walker               |
            |  - AST evaluator          |
            |  - method tables          |
            |  - builtin dispatch (gen) |
            +---------------------------+
                        |  sp_RbVal
                        v
            +---------------------------+      +----------------------+
            | libspinel_rt              | <--- | AOT code (spinel -c) |
            |  sp_poly_*, GC, heap      |      |  --ext-entry exports |
            +---------------------------+      +----------------------+
```

### 3.1 Values

The walker uses `sp_RbVal` as its only value type:

```c
typedef struct { int tag; int cls_id; union { sp_int i; const char *s; sp_float f; sp_int b; void *p; } v; } sp_RbVal;
```

The tags are INT, STR, FLT, BOOL, NIL, OBJ, SYM, CLASS, ENCODING and BIGINT
(`lib/sp_gc.h`). An ENCODING value holds the name of the encoding. The
runtime tags a String as UTF-8 or ASCII-8BIT only, so an Encoding of
another name does not change the bytes. The walker roots each live value with
`SP_GC_ROOT_RBVAL`. The walker stack is then visible to the spinel GC.

### 3.2 Builtin dispatch

The spinel runtime has no `send` by name. The compiler owns the map from a
method name to C code. The map is `bop_rows[]` in `src/builtin_ops.c`.

Fluxpinel generates part of its builtin dispatch from that table at build time
(`tools/bop_gen.c`):

- A `BOPE_TEMPLATE` row holds a C expression, for example
  `sp_str_center($r, $i0)`. The generator turns each such row into one
  wrapper per receiver variant:
  `sp_RbVal fx_bop_N(sp_RbVal recv, sp_RbVal *argv)`.
- The wrapper unboxes and boxes with the spellings of `ty_traits[]`
  (`src/types.c`). This table gives the C type, the box and the unbox of
  each builtin kind. Thus the wrapper converts values as the AOT code does.
- A row for every Array kind or every Hash kind gives one wrapper for each
  concrete kind (`sp_IntArray`, `sp_StrIntHash` and others).
- A row with a special emitter (`BOPE_ARRAY_SORT` and others) or with no
  emitter (`BOPE_NONE`) has its logic in the codegen C code. Fluxpinel writes
  these methods by hand.

The generator reads the spinel source of the checkout. A generated
wrapper calls the runtime function that the AOT output calls, so it gives
the same answer. A method that Fluxpinel writes by hand has no such tie
(section 3.2.1).

Several rows can share one receiver and one name. They differ in argument
count or argument kinds (`arg0`, `arg1`). The dispatcher selects a row by
`argc_min`/`argc_max` and by the tags of the arguments.

The generated wrappers cover the long tail: Rational, Complex, Time, IO,
MatchData, Range and others. The core of Array, Hash and String is mostly
outside the table. Fluxpinel writes these methods by hand:

- element access and operators (`[]`, `[]=`, `==`, `+`, `length`, `push`),
- methods with a block (`each`, `map`, `select`, `inject`). The walker
  must call its own blocks, so these methods are walker-native anyway.
  `src/prelude.rb` writes the rarer ones in Ruby (`each_index`, `fill`,
  `combination`, `step`). A call takes the prelude only when no C method
  takes the block (`src/prelude.c`). The prelude does not reopen the
  builtin class, so the other calls keep their speed.
- bang methods on String (`sub!`, `upcase!`). They change the receiver
  through the STRBUF handle.

`fx_builtin_call` (`src/builtin.c`) tries these sources in order:

1. the methods of one kind of receiver, written by hand: Hash, Array,
   String, Exception, IO, Time, Complex, Encoding and others.
2. the methods that take a block (`fx_iter`). For a call with a block,
   the prelude follows. After a miss, a method of Enumerable goes to the
   Array of the elements of a Hash, of a Range with an end or of an
   Enumerator of a known size (`fx_block_via_array`). A method that does
   not read its block in CRuby runs as a call with no block
   (`fx_block_unused`). Another miss is a gap, or `NoMethodError` when
   CRuby lacks the method too (`src/responds.c`).
3. the core methods, written by hand (`fx_core`). Most of them call one
   `sp_poly_*` function, for example `sp_poly_add` for `+`.
4. the `sp_poly_*` helpers that answer one method as a whole, for example
   `sp_poly_floor` for `floor`. A table maps the method name to the helper.
5. the generated wrappers. A row of a library (`io/console`) answers after
   its `require` only, as the rows of spinel do. When the rows of a name
   take no count like the call's, the call is CRuby's `ArgumentError`,
   with the counts of the rows.
6. the methods of Object (`fx_object_core`), then `NoMethodError`.

A hand-written core method follows the C that codegen emits for the same
call. For example, `String#split(sep)` calls `sp_str_split_drop_trailing`,
as `src/codegen_call_recv.c` does.

### 3.2.1 Risks of the builtin dispatch

The rows of `bop_rows[]` fall into four groups, and only one of them gives
a runtime function to call:

| Group | Example | Runtime function | Fluxpinel |
|---|---|---|---|
| gen | `String#upcase` (`sp_str_upcase($r)`) | yes | a generated wrapper |
| emitter | `Array#any?` (`BOPE_ARRAY_PRED0`) | no: codegen writes the C at the call | written by hand |
| none | `Time#utc` (`BOPE_NONE`) | the row only gives the type; codegen writes the C elsewhere | written by hand, or a gen row of the same method |
| skip | `Array#slice!(i, n)` (result `BOPR_SELF`) | yes | none yet: `bop_gen` cannot expand the row |

This gives these risks:

- **The same semantics holds only for the generated wrappers.** A method
  that Fluxpinel writes by hand is a second implementation. When spinel
  changes the C that it emits for the method, the hand-written method does
  not follow. The oracle finds such a difference only where a spinel test
  covers it.
- **A change of spinel can remove a wrapper.** When spinel moves a method
  from a template to an emitter, its wrapper goes, and the method becomes a
  gap until Fluxpinel writes it. `make regress` finds this for the methods
  that its tests use, and for no other method.
- **The build depends on the internals of spinel.** `bop_gen` links
  `src/types.c`, `src/sp_xalloc.c` and `src/builtin_names.c` of spinel. When these files use
  more of the analysis, `bop_gen` needs a stand-in for each new symbol
  (`builtin_class_id`, `g_one_string`). The console depends on the internal
  structs of prism (`src/load.c`). The build of Fluxpinel finds each break.
- **The binary keeps every wrapper.** The table of wrappers names each
  one, so the linker keeps each wrapper and the runtime functions that it
  calls, whatever the kernel uses. Fluxpinel alone is about 6 MB.

### 3.2.2 The builtin layer stays thin

Fluxpinel has two layers. The dynamic layer (the walker, its frames and
blocks, the method tables, `eval`, `binding`, `method_missing`,
`respond_to?`, the GC roots, the lock, the host glue) is what spinel does
not do at run time. It stays. The builtin layer (the hand-written methods
of section 3.2, and `src/prelude.rb`) stands in for what spinel does not
give the walker yet: a runtime function, a row of `bop_rows[]`, or an
entry that calls a builtin method by name. It shrinks as spinel grows.

[guidelines/builtins.md](guidelines/builtins.md) has the rules for a
change of the builtin layer. These checks find a change that does not
keep some of the rules:

- `make regress` runs the corpus with `FX_TRACE_SHADOW=1`, and
  `tools/builtin_census.rb` fails on a call that a method written for its
  receiver (sources 1 and 2 of section 3.2) answered while a generated
  wrapper fits it (a shadow). A core method that calls one `sp_poly_*`
  function (sources 3 and 4) is no shadow: it is the runtime of spinel too.
  `tools/shadowed_known.txt` lists the shadows that are known. A line
  with no reason is a method to remove. A line
  with a reason names what the row lacks for the walker (`$~`, the
  identity of the receiver, a form with more arguments): the method stays
  until spinel gives it, and the reason is the text of a spinel issue.
- `make census` prints the counts of the layer: the hand-written methods
  (`FX_IS` sites and prelude defs) and the generated wrappers. The first
  count goes down over time; the second follows spinel.
- The build turns off a generated wrapper that does not compile or link
  (`tools/bop_report.rb`), and the method of that wrapper is then
  undefined. `tools/bop_off_known.txt` lists the wrappers that are off,
  each with a reason. `tools/builtin_census.rb` fails on a wrapper that
  is off and that the list does not name, so a change of spinel cannot
  take a method away with no notice.

### 3.3 Walker

The walker evaluates the prism AST directly (`src/walk.c`).

- **Frames.** A scope (the program or one method call) keeps its locals in
  a C array on the stack. Prism gives each scope a list of local names. The
  index in that list is the slot. Each slot is a GC root.
- **Temporaries.** A C local that holds a value across a call that can
  allocate is rooted with `SP_GC_ROOT_RBVAL`, as generated code is.
- **Jumps.** `return`, `break` and `next` set a pending jump and its value.
  Each statement list stops when a jump is pending. A loop or a method call
  takes the jump that belongs to it.
- **Methods.** A top-level `def` adds the method to a table of the walker.
  A call with no receiver looks in that table first, then in the Kernel
  methods (`puts`, `print`, `p`).
- **One TU.** `src/main.c` includes `fx_tu.c`, the generated wrappers,
  `walk.c`, `builtin.c` and `iter.c`.

### 3.3.1 Blocks

- **Block value.** A call passes a `FxBlock` to the callee as a C
  argument. A block literal lives in the C frame of its call. The block
  keeps a pointer to its home frame, the frame where the program wrote it.
- **Block frame.** A block call makes a frame whose parent is the home
  frame. A local with depth `d` is in the frame `d` parents up. The block
  frame takes `self`, the lexical class and the method block from the home
  frame. Thus `yield` in a block yields to the block of the method.
- **Parameters.** A block that is not a lambda spreads one Array argument
  over two or more parameters. A missing argument is nil, and an extra one
  is dropped. A lambda checks the count, as a method does. Numbered
  parameters (`_1`) and `it` are supported.
- **Jumps.** `next` ends the block call. `break` ends the call that passed
  the block: the block boundary changes it to `FX_CTL_BREAK_BLOCK` with
  that call as the target. `return` ends the method that holds the block,
  or the lambda. A loop or a method call takes only a jump with its own
  target.
- **Proc.** A `FxProc` starts with a spinel `sp_Proc`, so the runtime
  reads `lambda?` and `frozen?` from it. Its `fn` is NULL: Fluxpinel answers
  every call of a Proc. `proc`, `lambda`, `->`, `Proc.new` and a `&b`
  parameter make one. `&proc`, `&:sym` and an anonymous `&` pass a block.
- **Method.** A `FxMethodValue` (`obj.method(:name)`) starts with a spinel
  `sp_BoundMethod`. Thus the runtime hashes it by the receiver and the
  name, as a Hash key needs. It keeps the method of the program that the
  name found, or no method for a builtin method, which a call sends by
  name. Its Proc (`to_proc`, `&m`) has a C block that calls the method.
  An UnboundMethod (`Mod.instance_method(:name)`, `unbind`) is the same
  value with the unbound flag of the runtime and no receiver. `bind`
  gives it one. A builtin method bound to a value of another class still
  sends by name: `Object.instance_method(:inspect).bind_call(nil)` runs
  `NilClass#inspect`.
- **Binding.** `binding` makes a `FxBinding` (`src/binding.c`), an
  instance of the native class `Binding`. It keeps the heap frame of the
  call, so the scope and the Binding share one set of variables, as a
  Proc does. `Binding#eval` and `Kernel#eval` with a Binding run the code
  in a new frame under the last frame of the Binding and keep that frame.
  Thus a later eval sees the locals of an earlier one, as the console does
  with its pieces (section 5.1). `local_variable_set` of a new name adds a
  frame of that one name: the scope of the call does not see it, as in
  CRuby. `local_variables` lists the frames from the newest, each name
  once. `dup` shares the frames and takes its own new ones from then on.
  `TOPLEVEL_BINDING` is the scope of the main program. The constant is
  there before the libraries of `-r` load, so a library can read it. The
  libraries load in the frame of the main program before its first
  statement, and a backtrace does not name a top frame that has run no
  statement. The default file of
  an eval names its call, `(eval at FILE:LINE)`, as CRuby's does; `__dir__`
  is nil in such an eval and `require_relative` has no base path.
- **Lifetime.** The home frame is on the C stack. Each frame has a serial
  number and an entry in a stack of serials on the heap
  (`FxFrameStack`). Each fiber that runs walker code has its own stack
  (section 3.3.5). A block keeps the stack, the serial and the depth of
  its home frame. A frame pops its entry when its C scope ends (a
  `cleanup` attribute). The check reads only the heap stack, never the
  stack memory of a frame that ended. A raise skips the cleanup with
  `longjmp`, so a rescue cuts the heap stack back to its own depth.
- **Heap frames.** A Proc can outlive the scope of its block, and every
  Proc comes from `fx_block_proc`. There the home frame moves to the
  heap (`FxEnv`), as an env of mruby does:
  - The env takes a copy of the frame and of its slots.
  - The frame on the C stack runs on with the slots of the env. Thus the
    scope and the Proc see one set of variables.
  - The parent frames move too, since a block reads their locals.
  - The block of the frame moves as a Proc, so `yield` in the Proc works
    after the method returns.
  - The collector is generational, so a store into a slot of an env takes
    the write barrier (`fx_local`).
- **Dead homes.** A Proc runs after its scope ends. A `return` or a
  `break` in it then raises LocalJumpError, as in CRuby. A block literal
  that is not a Proc never outlives its call. A call of one whose home
  frame on the C stack has ended is still a gap, as a safety net.
- **Builtins with a block.** No runtime function calls a block, because
  codegen emits each builtin with a block as an inline C loop. `src/iter.c`
  writes these methods on the poly API: the Enumerable methods of Array
  and of an Integer Range, the Array mutators (`map!`, `select!`, ...),
  `Integer#times`/`upto`/`downto`/`step`, `String#each_char`, `tap`,
  `then`, `Array.new(n) { }` and `loop`. The prelude writes rarer ones
  in Ruby (section 3.2). A builtin method with a block that neither has
  stops as a gap, since a generated wrapper would drop the block. A
  collector with no block (`a.map`, `a.select`) answers an Enumerator
  that remembers the method, so `a.map.with_index { }` collects as `map`.

### 3.3.2 Exceptions

- **Value.** An exception is a spinel `sp_Exception`. It names its class
  (`cls_name`). For a class of the program, the name is the `FxClass`
  name, and `sp_user_exc_parent_fn` answers its superclass. Thus
  `sp_exc_cls_matches` and the report of an uncaught exception see the
  classes of the program (`src/exc.c`).
- **Backtrace.** A raise unwinds the frames on the C stack before a
  handler runs, so each frame stack keeps a record per depth on the heap
  (`FxTrace`): the statement or call under evaluation, the method or
  block, and the kind of frame. A landing (`FX_TRY_LANDED`) reads the
  records of the unwound frames before it cuts them, and puts the lines
  (`file:line:in 'A#m'`) on the exception, unless it has them already.
  A frozen exception gets no lines, as in the code that spinel emits:
  the runtime raises a frozen exception that has a backtrace as a copy.
  `Kernel#caller` reads the same records, and `Kernel#caller_locations`
  makes a `Thread::Backtrace::Location` of each (`src/location.c`, an
  instance of a native class, as a Binding is), which holds the path,
  the line, the label and the base label of its line.
  `Exception#backtrace_locations` is nil: a landing keeps the lines only.
  A builtin method that the walker calls has a record too, with no frame
  (`fx_bt_builtin_enter`): the backtrace has `Array#each` and
  `Kernel#Integer` where CRuby has them, named by the class or module
  that owns the method in CRuby (`fx_rs_owner`). A method of Enumerable
  with a block has the `each` of its receiver above it. The operators of
  the fast path make no record. A division of Integers by 0 leaves the
  fast path, so the error of `a / 0` has the line `Integer#/`. The
  methods that CRuby calls inside a builtin method (`File#initialize`
  under `IO.open`) have no line. The main program runs under
  a handler (`fx_run_main_source`) that gives an uncaught exception its
  backtrace and raises it again, with `sp_bt_enabled` set, so the report
  of the runtime prints the frames as CRuby does.
- **Creation.** `k.new` for a subclass of Exception makes an
  `sp_Exception` and calls the `initialize` of the program, if any.
  `super(msg)` from it reaches the builtin `initialize`, which sets the
  message. An exception keeps its ivars in a hidden object, as a class
  does. A copy that the runtime makes takes them through the hook
  `sp_exc_bivar_copy_fn` (`fx_exc_copy_hook`).
- **Handlers.** `begin`/`rescue` pushes a handler of the runtime with
  `setjmp`, in the shape of the code that spinel emits. A rescue clause
  runs outside the handler, so a raise in it goes to the next handler out.
  A clause matches by `sp_exc_cls_matches`, and a module by `is_a?`.
- **Ensure.** `ensure` is a second handler around the rescue part. The
  ensure clause runs after the body, after a jump (`return`, `break`)
  and after a raise, which then goes on. A jump in the ensure clause
  takes the place of the passing jump or raise.
- **Landing.** A landing restores the GC roots and the rescue stack from
  the marks of the handler, as generated code does. It also cuts the
  frame stack of Fluxpinel (section 3.3.1).
- **Catch.** `catch` pushes a catch entry of the runtime, in the shape of
  the code that spinel emits. `throw` calls `sp_throw_boxed`, which runs
  the ensure clauses between and lands at the entry of the tag. A catch
  with no tag makes a new Object as the tag. Each handler of the walker
  lets a throw that passes it go on (`sp_unwind_resume`). No rescue
  clause takes a throw. A throw with no catch in the fiber of an
  Enumerator's walk ends that fiber, and `sp_Fiber_resume` throws again
  in the fiber that walks. The fiber of `next` raises
  UncaughtThrowError.
- **Missing methods.** A program that rescues `NoMethodError` can hide a
  method that Fluxpinel lacks. The oracle still sees the trace of the missing
  method when the output differs.

### 3.3.3 Regexp

- **Value.** A Regexp is a compiled pattern of the runtime
  (`mrb_regexp_pattern`), boxed with `SP_BUILTIN_REGEX`. The runtime
  allocates it with `malloc` and never frees it, as in AOT code. A literal
  compiles once, at its first evaluation, and a table keyed by the node
  keeps the pattern (`src/re.c`). An interpolated literal compiles at each
  evaluation, but once with `/o`.
- **Methods.** spinel emits the String methods that take a Regexp from
  codegen code, so Fluxpinel writes them on the runtime helpers:
  - `=~`, `!~`, `match`, `match?` and `===`.
  - `sub`, `gsub` and their bang forms, with a String, a Hash or a block.
  - `scan`, `split`, `index`, `rindex`, `[]`, `slice!`, `[]=`,
    `partition`, `rpartition` and `start_with?`.

  A MatchData answers most methods through the generated wrappers.
- **`\X`.** The engine refuses a grapheme cluster: spinel carries no
  grapheme-break tables. Fluxpinel spells `\X` out before the compile,
  from the tables that the engine has and a few ranges (`src/re.c`), and
  `String#grapheme_clusters` scans with the same pattern. The answer is
  that of CRuby for combining marks, emoji ZWJ sequences, flags, skin
  tones, Hangul jamo and CR LF. The Prepend and Indic conjunct rules of
  UAX #29 are not in it: an accepted difference.
- **Registers.** `$~`, `$1` and the other match globals read the registers
  of the runtime. A method whose body has a Regexp literal or a call of the
  match family saves the registers of its caller and puts them back on
  exit (`sp_re_frame`). Fluxpinel finds these methods by a walk of the body at
  the first call.
- **Subject.** A match reads a copy of a String that can change. `$~`
  keeps the subject, so a later `slice!` or `gsub!` does not change it.

### 3.3.4 Global variables

- **Store.** A global variable of the program lives in a table of Fluxpinel
  (`L.globals`), and the mark hook marks it. A global that no code has
  assigned reads nil (`src/global.c`).
- **Special globals.** A special global reads the state of the runtime, as
  the code that spinel emits does:
  - `$stdin`, `$stdout` and `$stderr` read the IO handles of the runtime.
  - `$?`, `$$`, `$0`, `$/`, `$LOAD_PATH` and `$LOADED_FEATURES` read
    their runtime values.
  - `$VERBOSE` and `$DEBUG` read false until the program assigns them.

  An alias (`$-v`, `$PROGRAM_NAME`, `$:`, ...) names the same global, and
  so does one the program makes (`alias $new $old`, a table of
  `L.gvar_aliases` that `fx_gvar_canon` reads): a read, a write and
  `defined?` go to the name the alias stands for, a special global
  included, so `lib/English.rb` is the aliases of CRuby's library of
  the name. An assignment to a writable special global goes into the
  table, and a read prefers the table.
- **Output.** After `$stdout = obj`, Kernel#puts, #print and #p write to
  obj, as in CRuby. An assignment of an object with no `write` method
  raises TypeError.
- **IO methods.** spinel emits `IO#puts`, `#print`, `#write` and `#<<`
  from codegen code, so Fluxpinel writes them on `sp_File_puts_val` and
  `sp_File_write_poly`. The other IO methods go through the generated
  wrappers.

### 3.3.5 Fibers, threads and generators

- **One body.** The runtime runs a fiber body on a C stack of its own,
  and a green thread and a generator Enumerator are fibers too. Fluxpinel
  gives all of them one body, `fx_fiber_body`, which calls a block of
  the program on that stack (`src/fiber.c`). The fiber carries the block
  in its `user_data`, which the collector marks.
- **Arguments.** A Fiber block takes what the first `resume` passes. A
  Thread block takes the arguments of `Thread.new`. A generator block
  takes the yielder of the runtime (`SP_BUILTIN_YIELDER`), whose `<<` is
  `Fiber.yield`.
- **Frame stacks.** Fibers interleave their frames, so each fiber that
  runs walker code has its own frame stack. `fx_fiber_body` makes it,
  and `fx_fs` finds it again after a switch, by the running fiber
  (`sp_fiber_current`). A fiber that Fluxpinel did not start is a root fiber,
  and it shares the frame stack of the main program. The runtime swaps
  the GC roots and the rescue handlers itself.
- **Stack size.** Fluxpinel requests 8 MiB per fiber stack on 64-bit targets
  and 1 MiB on 32-bit targets. Recursive calls through a block keep several
  walker frames live per Ruby call. `SPINEL_FIBER_STACK` overrides the request.
- **Runtime variant.** spinel links a program that uses threads with the
  threaded runtime (`libspinel_rt_mt.a`, `-DSP_THREADS`). Only that
  variant has the full scheduler: `sleep` and I/O park a green thread,
  and `Thread#wakeup` and `Mutex#sleep` exist. Fluxpinel links it by default
  (`THREADS=1`); `THREADS=0` links the single-threaded runtime.
- **Scheduling.** Fluxpinel starts the scheduler at startup, since the threaded
  runtime needs its root fiber before any fiber runs, and drains it at the
  end of the program. A `while` back-edge and a block call poll
  the safepoint flag, as AOT code does at a back-edge. A thread switch
  thus comes only where no jump is pending.
- **The walker lock.** The state of the walker (`L`) is not shared between
  OS threads. A green thread holds one lock while it runs walker code
  (`src/fx_tu.c`): the body of a Thread of the program, a call of the
  kernel into Fluxpinel, and a hook of the runtime on a value of the
  program. The lock is a Monitor of the runtime: a waiter parks and frees
  its worker. A wait in the runtime (I/O, `sleep`, a Queue, a safepoint
  poll, an `ffi_func` call) and a call of an entry of the kernel give the
  lock up for their time (`FX_UNLOCKED`), and a rescue landing takes it
  back (`FX_TRY_LANDED`). The way back can park too, when another thread
  holds the lock, and a collection runs in that park: a wait whose result
  is a value of the heap names it as a root until the lock is back
  (`FX_UNLOCKED_ROOT`). `tools/park_audit.rb` reads the runtime for the
  functions that park and checks each call of them (`make park-audit`).
  The host build thus keeps the workers of the kernel. The standalone command sets `SPINEL_WORKERS=1`, since the walker
  runs all its Ruby code, one thread at a time.
- **Files that load.** A `require` holds a mutex on its file while the
  file runs, and an autoload one on its constant. Another thread locks
  the mutex to wait and then looks again. Until the file of an autoload
  has run, the constant that it defines belongs to the loading fiber
  (and the walk of an Enumerator there), and another thread still finds
  an autoload. A wait on the loading thread itself, or two threads that
  wait for each other, raise as a Mutex does.
- **Blocking calls.** I/O, `sleep`, and a wait on a Queue or a Mutex park
  a green thread in the scheduler. A call that blocks in the OS stops
  every thread until it returns. An example is an `ffi_func` call that
  blocks.
- **Iteration.** A generator Enumerator is the runtime's, so the generated
  wrappers answer `next`, `peek`, `take`, `size` and `rewind`. A method
  with a block reads the items one at a time through a walker of the
  runtime (`sp_enum_walker_boxed`). Thus `find` on an endless generator
  stops at the hit. `loop` ends at a StopIteration and answers its
  result.
- **Home frames.** A fiber runs a Proc of its block, so the home frame is
  on the heap (section 3.3.1). A Thread or a generator made in a block or
  a method that returns before it runs works: for example
  `3.times.map { Thread.new { } }`.

### 3.3.6 Source files

- **Load at run time.** spinel splices a required file into one source at
  compile time. Fluxpinel loads it at run time, as CRuby does: the file runs
  once, at the first `require_relative`, as a top-level program of its
  own. Self is main, the definee is Object, and its locals are its own
  (`src/load.c`).
- **One constant pool.** Each file has a prism parser of its own. A node
  names a local, a method or a constant by an id in the constant pool of
  its parser, so all the parsers share one pool (`L.pool`). The pool only
  grows, and an id stays valid. Once the parse finishes, the source keeps
  the newline offsets, starting line and encoding. Fluxpinel releases the
  parser before calling `Warning.warn`.
- **File of a node.** A source keeps its bytes, and a node points into
  them. Thus Fluxpinel finds the file of a node by the address. `__FILE__`,
  `__LINE__`, `__dir__`, `require_relative` and the message of an
  unsupported node read it.
- **Paths.** `require` and `require_relative` accept a String or an object
  with `to_path` or `to_str`. `require_relative` resolves from the real path of the file of
  the call, and adds `.rb`. A file with a real path that is loaded already
  answers false. `require` of a path (`./x`, `../x`, `/x`) resolves from the
  current directory. After a file runs, `$LOADED_FEATURES` has its real
  path. A file whose run raised, or that a throw left, is not loaded: the
  next require runs it again, and the autoload of a constant whose file
  raised or threw stays, as in CRuby.
- **Library names.** spinel resolves `require "json"` at compile time
  (`src/spinel_parse.c`). Fluxpinel resolves the name at run time in the same
  order:
  - `lib/<name>.rb` of Fluxpinel comes first: a feature that spinel writes
    at compile time, whose package is a stub (`forwardable`), or a library
    that Fluxpinel has a file of its own for (`delegate`).
  - `packages/<first>/<name>.rb` of spinel is the package. The first
    segment of the name selects the package. The file runs once, and its
    `<name>.share.rb` follows it when that file exists.
    After loading the Psych package, Fluxpinel loads
    `lib/fluxpinel/psych.rb` to read and write Ruby objects as YAML, and the
    package's `psych_nodes.rb` and `psych_scalar_scanner.rb` (the node/event
    API and scalar scanner, which ride `require "psych"` as CRuby's do).
  - A feature of the runtime (`socket`, `ostruct`, `monitor`, `time`,
    `io/console`) and a core capability (`thread`, `fiber`, `rbconfig`,
    ...) load nothing. The require answers false. `io/console` turns on
    `IO#winsize`, `winsize=`, `raw`, `raw!` and `noecho` (`src/global.c`),
    which an IO does not answer before the require, as in CRuby.
  - A file of a gem of RubyGems runs (`fx_gem_lib_find` in `src/load.c`).
    The gem directories are those of `GEM_HOME` and `GEM_PATH`. With
    neither, the `ruby` of `PATH` tells its `Gem.path`, once. The search
    reads `gems/NAME-VERSION/lib` of each directory, and takes the newest
    version that has the file. The lib directory joins `$LOAD_PATH`, so
    the other files of the gem load from it. For a file that no
    `lib` has, the search takes the require paths of each gem from the
    `# stub:` line of its gemspec (`lib/concurrent-ruby`). After a
    `require "bundler/setup"` (`lib/bundler/setup.rb`), the search reads
    the directories of the gems that `Gemfile.lock` names and no others.
    It stays the last step of a require, so a library of spinel or of
    Fluxpinel comes before a gem of the lock. A binary of `xpin compile`
    does not search: the build finds the gems, and the binary has their
    files (section 3.3.21). `Bundler.require` reads
    `.bundle/spinel.require`, which `xpin bundle` writes (section 3.3.20).
  - Any other name is a LoadError. spinel refuses it at compile time under
    `--strict-require`, and ignores it with a warning otherwise.
- **The libraries in the binary.** The Ruby files of the libraries are in
  three directories: `packages/` and `builtins/` of spinel, and `lib/` of
  Fluxpinel. The make variable `EMBED` selects where a binary reads them.
  - `EMBED=0` (the default): the binary holds the paths of the three
    directories and reads the files at run time. It runs on a machine that
    has the checkouts at those paths. A change of a file in `lib/` needs
    no build.
  - `EMBED=1`: `tools/embed_gen.rb` writes the files as a table of C, and
    the binary holds them. The files have paths under `/@fluxpinel/`
    (`/@fluxpinel/packages/json/json.rb`), which no file system has. The
    loader reads a path under that root from the table only
    (`src/load.c`), so the binary reads the same libraries on each
    machine. `__FILE__`, `$LOADED_FEATURES` and a backtrace show those
    paths.
  - `make host EMBED=1` gives a host binary that runs with no checkout of
    spinel or Fluxpinel. `make test-embed` runs the tests on a build with
    `EMBED=1`.
  - `EMBED_EXTRA` adds directories of a program to the table, as
    `NAME=DIR` pairs. `DIR/a/b.rb` has the path `/@fluxpinel/NAME/a/b.rb`.
    A `require`, a `load` or `Fluxpinel.load` of that path reads the
    table, and a `require_relative` in such a file reads its neighbor.
    Each `.rb` file under `DIR` goes in (a directory named `test` also;
    the three directories of the libraries leave theirs out).
  - Some methods of File read a path of the table (`src/file.c`):
    `exist?`, `file?`, `directory?`, `readable?`, `writable?`, `size`,
    `read`, `binread`, `readlines` and `foreach`. A directory is a path
    with a file of the table below it. `writable?` answers false.
    `readlines` and `foreach` take a separator and `chomp:`, and no
    limit. An empty file has no line, also with a nil separator. The
    paragraph mode leaves the newlines at the start of the file out. A
    `read` with a length answers a binary String, and so does `foreach`
    with a binary `mode:`. A read of the disk gives the same answers.
  - `File.open` and `File.new` open a file of the table for a read. The
    mode is a String that only reads (`r`, `rb`, `rt`, with an encoding
    or not) or an Integer of flags that only reads (`File::RDONLY`). The
    File reads a copy of the bytes. On Linux the copy is a file of the
    memory (`memfd_create`), and no file system takes a write. On
    another system, or with no `/proc`, the copy is a file of the
    temporary directory, which has no name after the open. That copy
    goes in `TMPDIR`, or in `/tmp` when `TMPDIR` takes no file. Any
    other mode asks the disk, which has no such path.
  - `Dir.glob` and `Dir[]` list the table when the pattern or `base:`
    is a path of the table. A match is a path that `File.fnmatch` takes
    with `FNM_PATHNAME` and the braces. The start of a match is the
    start of the pattern as the program wrote it, so a `..` stays. A
    pattern with `/` at its end takes the directories only. A `..`
    after the first wildcard has no match. A pattern that ends with
    `**/` lists the directories of one level only. `Dir.exist?`, `Dir.children`,
    `Dir.entries`, `Dir.each_child` and `Dir.foreach` answer for a
    directory of the table. `File.stat` and a Dir handle (`Dir.new`) ask
    the disk, which has no such path.
  - The libraries of IRB (`--irb`, `--irb-port`, section 4.2) and each
    other file that a program names are files of the disk in each mode.
    A binary of `xpin compile --with-irb` is the exception: its table
    has the libraries of IRB (section 3.3.21).
- **Warnings of the parser.** A source with no error can have warnings
  of prism (a duplicated Hash key, `= literal` in a conditional). Each
  one goes to `Warning.warn` as `path:line: warning: message`, as in
  CRuby: for the main program, a `require`, a `load`, an autoload and an
  `eval`. `$VERBOSE` false leaves out the ones that prism marks for `-w`,
  and `$VERBOSE` nil leaves out all of them. A `Warning.warn` of the
  program gets them, and one that raises ends the load of the file.
- **Autoload.** `autoload(name, path)` records the path on the module
  (`src/object.c`). The first read of the constant loads the file, as a
  require of the path does. `defined?` does not load it. `Set` is such a
  constant of Object: spinel loads its package when a program names `Set`,
  and so does Fluxpinel. Thus `require "set"` answers false. `RbConfig`
  and `Gem` are such constants too, from `builtins/*.rb` of spinel, which
  its parser splices when a program names them. `--disable-gems` leaves
  them out, as CRuby without RubyGems has neither; a `require` of
  `rbconfig` then loads its file and answers true, and a `require` of
  `rubygems` loads both files, as the rubygems of CRuby requires
  rbconfig, so a later `require "rbconfig"` answers false. After
  `RbConfig` loads, by the autoload or by such a require,
  `src/load.c` runs a source `(rbconfig)` that defines `RbConfig.ruby` as
  the real path of the binary: spinel's answers `"ruby"`, for a compiled
  program with no Ruby of its own, and its `CONFIG` directories are a
  conventional prefix, which stay.
- **Enumerator::Lazy.** `Enumerator::Lazy` is such a constant of
  Enumerator, from `lib/fluxpinel/lazy.rb` of Fluxpinel. spinel compiles
  a chain of lazy calls to one loop and has no Lazy object in its runtime,
  so the class is Ruby code of Fluxpinel. `lazy` of a builtin collection
  or of an Enumerable object makes `Enumerator::Lazy.new(self)`
  (`src/iter.c`). The class is a subclass of the builtin Enumerator. It
  writes every method it answers, so its instances need no builtin part
  (`src/object.c`). Its helper methods have names that start with
  `__fx_`, and `instance_methods` shows them, which is a difference from
  CRuby.
- **Enumerator::Chain.** `Enumerator::Chain` is such a constant too, from
  `lib/fluxpinel/chain.rb`. `chain` of an Enumerable value and `+` of an
  Enumerator make `Enumerator::Chain.new(self, *others)` (`src/iter.c`).
  The runtime of spinel has a chain that holds the values of its sources.
  Fluxpinel does not use it, as a source with no end has no such Array.

### 3.3.7 FFI

- **Run time, not compile time.** spinel reads `ffi_func` and its kin at
  compile time and emits a direct C call for each function. Fluxpinel meets the
  same declarations in a module body at run time (`src/ffi.c`):
  - `ffi_lib` opens the library with `dlopen`: `libNAME.so`, or
    `libNAME.dylib` on macOS, or a versioned name when only that exists.
    On macOS it also looks in the directories of Homebrew. It does not
    open `libcrypto.dylib` or `libssl.dylib` of the system with no
    version, because macOS ends a process that does.
  - `ffi_func` declares a singleton method of the module (`FX_M_FFI`).
    Its first call finds the symbol with `dlsym`, and each call goes
    through libffi with the C types that the declaration names.
  - `ffi_const`, `ffi_buffer`, `ffi_read_<width>`, `ffi_read_ptr` and
    `ffi_write_*` follow `docs/FFI.md` of spinel.
  - A `:binstr` return is a binary String of `sp_ffi_bin_len` bytes, as
    in spinel.
- **Values.** The argument and return conversions follow the type table
  of `docs/FFI.md`. A `:ptr` is an `SP_BUILTIN_FOREIGN_PTR` box, which the
  collector does not follow, and NULL is nil. An `:int_array` or a
  `:float_array` argument is a C copy of the Array for the call.
- **Runtime functions.** An `ffi_func` with no `ffi_lib` can name a
  function of the runtime (`sp_net_shell_capture`). Fluxpinel links with
  `-rdynamic`, so `dlsym` finds the runtime functions in the binary.
- **native_func.** A package binds a C function with `native_func :name,
  [types], ret, "csym"`. Fluxpinel calls it through libffi, as it calls an
  `ffi_func`. The types follow `native_c_type` in `codegen_util.c` of
  spinel:
  - `:any` passes and returns an `sp_RbVal` by value, as a libffi struct.
  - `:string` is a String of the runtime, and `:string?` is one or NULL.
  - A `:cstring` or `:cbinstr` return is a buffer of the callee. Fluxpinel
    copies it, and a `:cbinstr` copy is binary.
  - `:int` is an `sp_int`, `:float` a double and `:bool` an `sp_bool`.
- **Package objects.** The Makefile links the object of each package
  (`sp_json_mt.o`, ...) and the libraries of its `ffi_lib`. It also keeps
  each bound function of the runtime archive in the link with `-Wl,-u`.
  `tools/native_link.rb` reads these from the packages.
- **Native classes.** A package binds a C struct as a class with
  `native_struct` (StringIO, StringScanner, `OpenSSL::X509::Store`):
  - The struct starts with the class id, so an instance is an object of
    the class for the dispatch of Fluxpinel. It has no ivars.
  - `native_new` binds a constructor, which takes the class id first.
    `native_method` binds a method, which takes the struct first.
  - The bindings of one name form one method of the class. A call takes
    the binding that spinel would pick at compile time: of the bindings
    of its arity, the first that takes each argument as is, else the
    first of the arity, else one with a `:rest`.
  - A subclass of StringIO works: `Sub.new("abc").read` answers
    `"abc"`. `native_share` has no effect: a StringIO does not write
    into the String that it was made on, as it does under
    `--share-strings`.
- **Callbacks.** `ffi_callback` declares a type for the arguments of the
  `ffi_func`s of its module. A call gives such an argument a Method or a
  Proc, and a closure of libffi calls it with the C arguments as values.
  The closure takes the walker lock, as the call gave it up. C keeps the
  function pointer, so each closure and its value stay for the run.
- **The ffi gem.** The ffi package of spinel keeps the functions of
  `attach_function` in a table on the module, and spinel defines a method
  for each at compile time. Fluxpinel answers a missed call on a module
  that extends `FFI::Library` from that table (`fx_ffi_attached`), and a
  variable of `attach_variable` the same way. The fiddle package keeps the
  functions of `Fiddle::Importer#extern` in a table of its own and answers
  `__ffi_attached?`; a missed call on a module that extends the importer
  asks it.
- **ffi_source.** spinel compiles a fragment into the C of the program.
  Fluxpinel keeps each fragment, in the order the module bodies run. The
  first call of a function that `dlsym` does not find compiles the
  fragments that wait into a shared object, and opens it with
  `RTLD_GLOBAL` (`fx_ffi_sources_build`):
  - The compiler and its flags are `cc` and `cflags` of the kit, with
    the flags of each `ffi_cflags`, `-fPIC -shared` and the
    `global-dynamic` TLS model.
  - The file starts with the headers of the C library that adapters use,
    `sp_types.h` and `sp_ffi_bin_len`, the variable of the binary. It
    does not include `spinel_rt.h`: the constructors of that header would
    set the hooks of the runtime again, to the copies in the object. A
    fragment that needs a type of the runtime does not compile.
  - The object goes in a cache: `FLUXPINEL_CACHE`, else
    `fluxpinel/ffi_source` under `XDG_CACHE_HOME` or `~/.cache`. Its name
    is a hash of the compiler, the flags, the revision of spinel and the
    text, so a later run opens it with no compile. A cache directory that
    another user owns, or that the group or others can write, is refused.
  - A fragment that runs after a compile goes in the next object, and
    does not see a static function of an earlier one.
  - With no kit, with no compiler, or when the fragment does not compile,
    the call raises `NotImplementedError`, and the message tells why (the
    log of the compiler, for a fragment that does not compile).
- **Limits.** `ffi_struct`, a variadic function and an `IO::Buffer`
  argument are gaps. `FFI=0` builds Fluxpinel with no libffi, and then
  every FFI declaration and every native binding is a gap.

### 3.3.8 Speed

The walker is slower than CRuby.

Most of the cost of the walker is not the walk over the AST. It is the
work that each call does again on each run:

- **Dispatch by String.** A call finds a builtin method by its name: a
  chain of `strcmp` in each core file (about 500 comparisons in `src/`),
  then a search of the generated rows (`fx_bop_find`). A frequent method
  at the end of a chain pays for each comparison before it.
  `fx_fast_call` answers the commonest calls first, by the Symbol: the
  operators of two Integers or two Floats, `Integer#[]`, `==` and `===`
  of two Symbols, `Array#[]`, `[]=`, `<<`, `size`, `length`, `Hash#[]`
  and `String#<<` with a String argument.
  A program that defines one of the names for a builtin class turns the
  calls of that class off (`fx_fast_off`). The calls of the other classes
  stay on.
- **Lookup.** `fx_find_method` goes over the entries of the ancestors
  and searches each method table. The record of a call
  node keeps the last answer for an object of the program (measure 3).
  One global cache keeps the answer for each (class, Symbol), a miss
  included. A change of a method table or of the ancestors increments one
  generation, and thus clears every entry.
- **The name.** `fx_sym` keeps the Symbol of each constant id of prism,
  so the walker interns a name once. A call still passes the name to the
  builtin dispatch as a C string. `fx_name_sym` turns the text of a Symbol
  back into the Symbol by its pointer, with no intern.
- **Instance variables.** The record of each node of `@x`, and each
  accessor, keeps the class id and the slot of its last access (measure
  6). A miss goes to one global cache of the slot for each (class,
  Symbol). A slot never moves, so an entry stays right: a slot that
  `remove_instance_variable` took, or that a write to a later slot passed
  over, holds a nil marked gone (`FX_IVAR_GONE`), which a read shows as
  nil and the lists, inspect and Marshal pass over.
- **Jumps.** After each evaluation, the caller reads `L.ctl` in memory to
  see a pending `return`, `break` or `next`.

The walker has these measures against the costs. Measures 4 and 5 are
on hold ([side-table.md](side-table.md), section 4):

1. **A side table of the nodes.** Each prism node has one record
   (`FxSide`) in a side table, and `fx_side` finds it by the node id. The
   parses number their nodes with one count, so a node id is unique in
   the process. A record keeps what the walker resolves once, such as
   the cache fields of the measures below. The prism tree stays as it
   is. [side-table.md](side-table.md) describes the table and its
   records.
2. **Symbols, no strings.** The walker interns each name once. A
   lookup compares Symbols and does no `strcmp` and no `sp_sym_intern`.
   Builtin dispatch after `fx_fast_call` compares the name as a C
   string.
3. **A method cache for each call node.** The record of a call node keeps
   the class id of the last receiver, the method that it found and the
   generation (`FxCallCache`). The cache serves only an object of the
   program, as the receiver or as self. It hits when the class id and the
   generation are the same. A definition, an `include` or an `extend`
   increments the generation, and thus clears every cache. A change of
   visibility writes the method in place, and the call checks the
   visibility of the method each time. A program defines its methods
   mostly at the start, so the caches stay valid at run time. The global
   cache of `fx_find_method` stays for a miss.
4. **Jumps in the result.**
5. **Specialized operators.**
6. **An instance variable cache.** The record of a node of `@x` keeps the
   class id and the slot that it found last (`FxIvarCache`). An accessor
   keeps the same cache in its `FxMethod`. The global slot cache stays
   for a miss.
7. **Accessors.** A method that `attr_reader` or `attr_writer` defines
   runs with no frame (`fx_invoke_b`).
8. **Frames.** The slots of a frame are one root frame of the runtime
   (`SP_GC_ROOT_FRAME`), with one push (`FX_FRAME`).

Two costs stay:

- **Calls into the runtime.** A builtin method is a function of the spinel
  runtime, and the walker does not make it faster.
- **Code generation.** The walker generates no code. A part of a program
  that needs the speed of native code moves to AOT code, and spinel
  compiles it.

### 3.3.9 The names of the command

The binary has four names. The last part of `argv[0]` picks the behavior
(`fx_invoked_as`, `src/xpin.c`):

| Name | Behavior |
|---|---|
| `ruby` | The interpreter, with the command line of `ruby`. It has no subcommand. |
| `irb` | IRB: the same as `--irb` before the arguments. |
| `fluxpinel` | The interpreter and the subcommands. |
| `xpin` | A short name for `fluxpinel`. |

- Another name is `fluxpinel`, so that a binary with a name of a build
  (`build/host/fluxpinel`, a copy) has the subcommands.
- Under `fluxpinel` and `xpin`, a first argument that is the name of a
  subcommand runs the subcommand (`fx_xpin`). The match is of the whole
  word. Any other first argument is an option or the file of the program:
  `xpin build` is the subcommand, and `xpin ./build` runs the file.
- `ruby` reads no subcommand, because tools call `ruby FILE` with any
  name of a file. `ruby build` runs the file `build`.
- The table `fx_xpin_cmds` holds the subcommands. A row with no function
  keeps the name of a subcommand that Fluxpinel does not have: it prints
  one line on stderr and exits with status 2. A row with `fx_xpin_ruby`
  is a Ruby program (sections 3.3.15 to 3.3.21).
- A host build with `KERNEL_MAIN` reads no name and no subcommand: all
  its arguments go to the entry.
- `make` makes `build/ruby`, `build/irb` and `build/xpin` as links to
  `build/fluxpinel`. The cases of `test/cli/cases.rb` with `:as` run the
  command by these names.

### 3.3.10 The install

`make install PREFIX=dir` gives a directory that runs with no checkout.

| Path | Contents |
|---|---|
| `dir/bin` | `fluxpinel`, and the links `xpin`, `ruby` and `irb` |
| `dir/lib/fluxpinel/lib` | `lib/` of Fluxpinel |
| `dir/lib/fluxpinel/libs` | the libraries of IRB (section 4.2) |
| `dir/lib/fluxpinel/spinel/packages`, `builtins` | the libraries of spinel, without the directories named `test` |
| `dir/lib/fluxpinel/kit`, and the other directories of `dir/lib/fluxpinel/spinel` | the build kit (section 3.3.14) |

- **The paths are in the binary.** A build with `PREFIX` holds the paths
  under `dir/lib/fluxpinel` in the place of the paths of the checkout
  (`LIB_DIR_FLAGS`, `GEM_DIRS_AS` of `tools/gem_dirs.rb`). The directory
  of an install does not move, as with CRuby. rbenv names the directory
  before the build, so a fixed path is sufficient.
- **A build of its own.** `make install` builds in `build/install`. One
  build directory has one `PREFIX` (the file `prefix_mode`), so the
  build of the checkout stays as it is.
- **`DESTDIR`.** The files go under `$(DESTDIR)$(PREFIX)`, for a package
  that installs into a staging directory.
- **The check.** `make test-install` installs into
  `build/install/prefix`, and `test/install.rb` runs the four commands
  there. It loads libraries of Fluxpinel, of spinel and of IRB. No file
  that a command loads is in the checkout or in the spinel checkout.

### 3.3.11 The build with no CRuby

The build runs small Ruby tools (`tools/*.rb`). A machine that installs
Fluxpinel has no CRuby, so Fluxpinel runs the tools itself. `BOOTSTRAP=1`
builds in two stages.

1. **The first stage** is `build/stage1/fluxpinel`, a Fluxpinel with no
   FFI and no object of a package. It takes each generated file from
   `pregen/`.
2. **The second stage** is `build/fluxpinel`. The make variable `RUBY` is
   the first stage. It makes the files that depend on the machine.

| File | First stage | Second stage |
|---|---|---|
| `responds.inc` | `pregen/` | `pregen/` |
| `prelude.inc` | `pregen/` | `pregen/` |
| the engine flags (`RUBY_VERSION` and its kin) | `pregen/` | `pregen/` |
| `off.flags` | `pregen/` | `tools/bop_report.rb` |
| `native.flags` | not used (`FFI=0`) | `tools/native_link.rb` |
| `gem_dirs.h` | empty | `tools/gem_dirs.rb` |

- **`make pregen`** writes `pregen/` from a build with CRuby. Only a
  CRuby makes `responds.inc`: the table holds the methods of its builtin
  classes. `prelude.inc` and the engine flags are the same on each
  machine. Git does not track `pregen/`; the source archive carries it.
- **`off.flags` of the first stage** is the list of the machine that ran
  `make pregen`. The second stage makes the list again with the compiler
  of this machine.
- **The tools need no library.** A tool that a bootstrap build runs uses
  only builtin classes, because the first stage has no FFI and the
  package `open3` binds C functions. `tools/bop_report.rb` runs the
  compiler with `IO.popen`.
- **The check.** `make test-bootstrap` runs `make pregen`, then a
  bootstrap build in `build/boot`. The first directory of `PATH` has a
  `ruby` that fails (`test/noruby`), so a rule that calls CRuby stops the
  build. The check compares `off.flags`, `native.flags` and `gem_dirs.h`
  with the ones of the build with CRuby, and runs the cases of the
  command line on the binary.
- A build of a checkout uses CRuby and has one stage.

### 3.3.12 The source archive

`make dist` writes `build/dist/fluxpinel-VERSION.tar.gz`. A machine with a
C compiler, `make` and libffi builds it with `make install PREFIX=dir`.
The build needs no git, no CRuby and no network.

The archive has its spinel in `deps/spinel` and its libraries in
`deps/libs`. In the archive, `SPINEL` names `deps/spinel` by default.

| Path | Contents |
|---|---|
| the root | the tracked files of Fluxpinel |
| `pregen/` | the files of `make pregen` (section 3.3.11) |
| `deps/spinel/` | the source of spinel at the commit of the checkout |
| `deps/libs/` | the libraries of IRB (section 4.2) |
| `.fluxpinel-dist` | the commit of spinel |

- **The source of spinel** has no `test` and no `benchmark` directory:
  they are most of its files, and a build does not read them. It has
  `vendor/prism` and `vendor/rbs`, which `make deps` of spinel fetches.
  It also has `lib/spinel_rt_responds_generated.h`, which the Makefile of
  spinel writes with ruby.
- **`.fluxpinel-dist`** changes the build. The build is a bootstrap
  build. It first runs the make of `deps/spinel` (the stamp
  `.fluxpinel-built`). It reads the commit of spinel from the file, not
  from git.
- **`make dist` stops** when the spinel checkout or the directory of
  Fluxpinel has a change. `DIST_DIRTY=1` takes the tracked files of
  Fluxpinel as the directory has them.
- **The check.** `make test-dist` makes the archive, extracts it, and
  runs `make install` there. The first directories of `PATH` have a
  `ruby`, a `git` and a `curl` that fail (`test/noruby`, `test/nonet`).
  Then `test/install.rb` checks the install (section 3.3.10).

### 3.3.13 rbenv

rbenv installs Fluxpinel as a version of Ruby, as it does mruby and
PicoRuby. RubyGems and Bundler are not a part of the install: a library
comes as a package of spin, and CRuby installs the gems of a Gemfile.

- **The definition.** ruby-build reads a definition, a file of shell,
  for each version. rbenv adds the directory `share/ruby-build` of each
  plugin to the definitions. A clone of the Fluxpinel repository in
  `~/.rbenv/plugins` is such a plugin, so `rbenv install fluxpinel-1`
  works with no change of ruby-build.
- **The contents.** The definition names the URL of the source archive
  and its SHA-256, and a function that runs
  `make install PREFIX="$PREFIX_PATH"`. `make rbenv-def` writes the file
  from `tools/rbenv_def.in`, with the checksum of the archive of
  `make dist`.
- **The archive is a `.tar.gz`.** ruby-build extracts gzip and bzip2
  only.
- **The order of a release.** The definition holds the checksum of the
  archive, so the archive comes first. The archive of a version does not
  hold its own definition.
- **The shims.** rbenv makes a shim for each file of `bin`. A shim runs
  the file by its path, so the name of the command reaches `argv[0]`
  (section 3.3.9).
- **The check.** `make test-rbenv` makes the archive and the definition,
  and runs ruby-build with them into `build/rbenv-test/prefix`. The
  archive comes from `RUBY_BUILD_CACHE_PATH`, so ruby-build fetches
  nothing. Then `test/install.rb` checks the install.

### 3.3.14 The build kit

`xpin build` makes a host build (section 3.6) on the machine of the user.
The build kit is the set of files that such a build needs.

| Part | Files |
|---|---|
| The compiler of spinel | `bin/spinel`, `bin/spin`, and the packages with their objects |
| The runtime of spinel | the headers of `lib`, the runtime archive of the interpreter and the one of a program with no thread, the headers of prism |
| The source of Fluxpinel | `src/*.c` and `src/*.h`, `kernel/fluxpinel.rb` |
| The tools | `tools/entry_gen.rb`, `tools/ivar_gen.rb`, `tools/c_box.rb`, `tools/embed_gen.rb` |
| The generated files | `bop_gen_out.c`, `off.flags`, `native.flags`, `prelude.inc`, `responds.inc`, `gem_dirs.h`, `libprism.a` |

- **`kit.conf` names each part.** The Makefile writes the file: a line
  `name=value` for each path, and for the flags of the compile and of the
  link. `xpin build` reads the flags and does not compute them, so the
  Makefile is the one place that knows them. The binary holds the path of
  `kit.conf` (`FX_KIT_CONF`).
- **In a checkout, the kit is the checkout.** `build/kit.conf` names the
  files of the checkout and of the spinel checkout.
- **`make install` copies the kit.** The files of Fluxpinel go to
  `dir/lib/fluxpinel/kit`, and the files of spinel go to
  `dir/lib/fluxpinel/spinel`. The `kit.conf` of a build with `PREFIX`
  names the copies. An install is 62 MB with the kit: the compiler of
  spinel is 20 MB of it.
- **No CRuby.** The interpreter runs the tools of the kit, as the second
  stage of a bootstrap build does (section 3.3.11).
- **A build with `EMBED=1` has no kit.** `xpin build` prints one line
  there and exits with status 2. `xpin bundle` needs no kit and runs.
- `xpin doctor` tells whether the C compiler and `kit.conf` are there.

### 3.3.15 xpin build

`xpin build` makes the binary of the interpreter with the native part of
a project. The settings are in the section `[fluxpinel]` of `spin.toml`:

| Setting | Value |
|---|---|
| `native_root` | The Ruby file where the native part starts. Spinel compiles it, with each file that it requires. |
| `main` | A method such as `App.main`. The binary starts there, and takes no script. |
| `on_stale` | `interpret`, `build` or `ask`, for `xpin run` (section 3.3.16). |
| `notice` | `on` or `off`, for `xpin run`. |

- **A Ruby program.** `src/xpin.c` gives the interpreter the command line
  `lib/fluxpinel/xpin.rb PROG KIT_CONF build`. A row of `fx_xpin_cmds`
  with the function `fx_xpin_ruby` is such a subcommand.
- **The settings.** `lib/fluxpinel/xpin/settings.rb` reads the section
  `[fluxpinel]` only. Each value is a string. A name that is not a setting
  is an error, so a wrong spelling does not pass. spin does not read the
  section.
- **The steps.** They are the steps of `make host`: spinel compiles the
  file of `native_root` as a kernel, the tools write `entries.c` and
  `ivars.c`, and the C compiler makes one binary. `main` is the entry of
  the kernel (`--ext-entry`, `FX_KERNEL_MAIN`). Each class of the kernel
  is visible by its name (`--ext-class all`).
- **The packages.** `xpin build` runs `spin flags` of the kit in the
  project first. spin finds the packages of `[dependencies]`, compiles
  their C code and prints one line (`lib/fluxpinel/xpin/flags.rb`). The
  line has three uses:
  - spinel gets the line as it is, so the native part can require a
    package. An unknown require is an error (`--strict-require`), as in
    `spin build`.
  - Each `--link` is an input of the link. A build with threads links
    `x_mt.o` for the `x.o` that spin names. A bound function
    (`ffi_func`) is then in the binary, where `dlsym` finds it.
  - The `-I` directories go in `$LOAD_PATH` after `-I` and `RUBYLIB`
    (`FX_XPIN_LOAD_PATH`), so the program can require a package.
- **A project with no `native_root`.** A package with C code is enough
  for a build. The binary is the interpreter with the C code of the
  packages, and it has no kernel. A project with no `native_root` and no
  such package is an error.
- **The consent for a build step.** A package can declare a build step
  of its own, and spin needs the consent of the user for it.
  `xpin build --allow-native-build` gives the option to spin. spin asks
  no question in `xpin build`: its input is `/dev/null`.
- **The output.** It is in `build/xpin` of the project. spin keeps
  `build` for output, so `spin clean` removes it.

| File | Contents |
|---|---|
| `build/xpin/fluxpinel` | the binary |
| `build/xpin/bin/NAME` | the executable of `bin/NAME.rb`, from `xpin build --executables` |
| `build/xpin/build.log` | the commands of the last build and their output |
| `build/xpin/built` | the stamp of the kit, the settings, the line of `spin flags`, the start and the time of the build, and each source file of the kernel |
| `build/xpin/work` | the files of the steps |
| `build/xpin/building` | the build that runs now: its process, the time of its start and its step |
| `build/xpin/failed` | the time of the start of the last build, when it failed |
| `build/xpin/background.log` | the messages of a build that `xpin run` started |

- **A file of the native part does not load again.** A program requires
  a file that is also in the native part, so that it runs with no native
  part too. In the binary, such a require runs nothing and answers
  `false`. `xpin build` writes the list of the files of the project and
  of its packages in the kernel (`sources.c`), and `fx_load_once` reads
  it (`FX_KERNEL_SOURCES`). A library of spinel in the kernel is not in
  the list: the interpreter has its own copy of it.
- **The executables.** `xpin build --executables` makes an executable
  for each `bin/NAME.rb` too: `build/xpin/bin/NAME`. A program of a
  project is a file of `bin`, as for `spin build` and `xpin run`. An
  executable is the binary of the project with a program inside
  (`lib/fluxpinel/xpin/program.rb`).
  - An executable has the main file, each file that the main file
    requires, and each file of the native part. They are rows of the
    table of section 3.3.21, beside the Ruby files of the libraries.
  - An executable takes no option and no script. Each argument goes to
    `ARGV`.
  - The interpreter of an executable runs the main file. It also runs
    each file of the program that is not in the native part.
  - The list of `sources.c` has the paths of the table. A require of a
    native file thus runs nothing. The fill of the kernel (section
    3.3.19) reads the source of a native file from the executable.
  - An executable reads no file of the project and no file of the kit.
    A `load` of a path that the program gets when it runs reads a file
    of the machine (section 3.3.21). The user changes such a script with
    no build.
  - A change of a file that is in an executable needs a build.
  - A project with `main` has no executable of this kind. Its binary
    starts in native code and takes no script.
  - The author of the project chooses the native part. Native code
    calls the interpreter through a block that it gets, or through the
    API of section 3.6.5, and in no other way.
  - Each executable is one more link. The option is thus not a setting
    of the project: a build with no option makes the binary alone.
- **The overflow mode is promote.** The interpreter alone promotes an
  Integer to a Bignum (section 4.3). A binary of `xpin build` has the
  same mode (`XPIN_INT_OVERFLOW`), for the interpreter and for the native
  part, so a program gives the same Integer with and with no native
  part.
- **A failure.** A failure that the user can repair prints one message
  and exits with status 1. A failed command shows the end of
  `build/xpin/build.log`. The binary and the executables of an earlier
  build stay until a build completes: each output goes to its place
  after the last step.
- **The time.** A build takes about 35 seconds for a small native part.
  The C compiler takes most of it: Fluxpinel and the kernel are one TU.
  A build of a project with a record prints the time of the last build
  first.
- **The check.** `make test-xpin` runs `test/xpin.rb` on the projects of
  `test/xpin`, with no `ruby` on `PATH`. It compares the output of the
  binary with the output of CRuby. The projects `deps` and `depaot` use
  the package `test/xpin/pkg/gauge`, which has C code. `make test-install`, `make test-dist`
  and `make test-rbenv` run the same checks with the kit of an install.

### 3.3.16 xpin run

`xpin run [NAME] [-- ARG...]` runs the program of the project the
fastest way that is ready (`lib/fluxpinel/xpin/run.rb`).

- **The program.** It is `bin/NAME.rb`, as in `spin run`. `NAME` can be
  absent when `bin` has one program. A project with `main` takes no
  `NAME`: its program starts at that method.
- **The check of the binary.** `lib/fluxpinel/xpin/record.rb` reads
  `build/xpin/built`. The binary is up to date when all of these hold:
  - the stamp of the kit is the one of the record,
  - `native_root` and `main` are those of the record,
  - each source file of the record is there, and is not newer than the
    start of the build,
  - `spin.lock` is not newer than the end of the build.
- **The cost of the check.** It runs no command and reads one file. A
  run with a binary that is up to date starts in about 10 milliseconds.
- **The stamp.** The stamp is the version of Fluxpinel, the revision of
  spinel and the time of the file of the interpreter
  (`lib/fluxpinel/xpin/kit.rb`). A new build or a new install of
  Fluxpinel is a new file, so each binary of a project is old after it.

| State of the project | What `xpin run` does |
|---|---|
| The binary is up to date. | It runs the binary. |
| The binary is old or absent, `on_stale` is `interpret`. | It runs the program in the interpreter, and starts a build in the background. |
| The binary is old or absent, `on_stale` is `build`. | It builds, then it runs the binary. |
| The binary is old or absent, `on_stale` is `ask`. | It asks on a terminal. With no terminal, it does as `interpret`. |
| The binary is old or absent, and a package has C code. | It builds, then it runs the binary. |
| The project has no `native_root` and no package with C code. | It runs the program in the interpreter. |

- **A package with C code.** The interpreter alone does not have the C
  code of a package, so the program cannot run there. `xpin run` builds
  first for each value of `on_stale`.
- **The packages of a run in the interpreter.** The interpreter gets
  the `-I` directories of `spin flags`. `xpin run` calls spin only for a
  project with a line in `[dependencies]`, and only when `spin.toml` or
  `spin.lock` is newer than the line of the last call
  (`build/xpin/work/spin.flags`).
- **The notice.** One line on stderr tells why the binary does not run
  and what runs. `notice = "off"` stops the line.
- **A native program in the interpreter.** For a project with `main`,
  the interpreter requires the file of `native_root` and calls the method
  with `ARGV`, as the binary does. `lib/fluxpinel.rb` gives the interpreter
  `Fluxpinel.load`, `Fluxpinel.eval` and `Fluxpinel.call`, which the
  binary has as C functions (section 5). `Fluxpinel.session` and
  `Fluxpinel.feed` need a binary.
- **The start.** `xpin run` calls `exec`, so the process of `xpin`
  becomes the program. The exit status and the signals are those of the
  program.

### 3.3.17 The build in the background and xpin status

`xpin run` starts a build and does not wait for it. `xpin status` shows
the build. `lib/fluxpinel/xpin/state.rb` holds the two files of the
state.

- **One build at a time.** `xpin build` makes `build/xpin/building` with
  an exclusive open, and deletes it at its end. A second `xpin build` of
  the project fails with one message. A file of a process that is not
  there does not count, so a build that a signal stopped does not block
  the next one.
- **The start of the build.** `xpin run` starts `xpin build --background`
  through a shell that ends at once. The build is then not a child of
  the program, and the program never waits for it. The build calls
  `setsid`, so an interrupt at the terminal does not stop it. Its
  messages are in `build/xpin/background.log`.
- **The binary of a program that runs.** A build renames the new binary
  over the old one. A program that runs the old binary keeps its file.
- **A build that runs now.** `xpin run` starts no second build. With
  `on_stale = "interpret"`, it runs the program in the interpreter. With
  `on_stale = "build"`, it waits for the end of the build.
- **A build that failed.** A build that fails writes
  `build/xpin/failed`. `xpin run` starts no build while no Ruby file of
  the project, `spin.toml` or `spin.lock` is newer than the start of
  that build. The notice tells so. `xpin build` always builds, and a
  build that completes deletes the file.
- **The cost.** A build uses one CPU for its time, about 35 seconds,
  while the program runs in the interpreter.

`xpin status` prints one of these on stdout:

| State | Output | Status |
|---|---|---|
| A build runs now. | its step, its time, and the time of the last build | 0 |
| The last build failed. | the end of `build/xpin/build.log` | 1 |
| The binary is up to date. | the time of the last build | 0 |
| The binary is old. | the cause, as the notice of `xpin run` gives it | 0 |
| The project has no build. | one line | 0 |

### 3.3.18 xpin check

`xpin check [--types] [FILE...]` shows the step of the project and what
stops the next one (`lib/fluxpinel/xpin/check.rb`). It makes no binary.

- **The run of spinel.** spinel writes the C of the native part only,
  with the flags of `xpin build`. `--defer-refusals` makes it tell each
  place that it refuses, and not only the first. `--warn-widen` makes it
  tell each parameter and each return that takes the slow path. The C
  compiler does not run, so a check takes less than a second.
- **The files of the check.** They are in `build/xpin/check`. A check
  does not touch the files of a build, so it runs while a build runs.
- **The step.** The settings give it: no setting (step 0), packages only
  (step 1), `native_root` (step 2), `main` (step 4). Step 3 has no
  setting of its own.
- **The files of the native part.** The `#line` directives of the C name
  them. The list has the files of the project and of its packages. A
  library of spinel (`builtins/enumerable.rb`) or a file of the kit
  (`kernel/fluxpinel.rb`) is in the C too, and is not in the list or in
  the counts.
- **The methods that the interpreter runs.** The check prints the list
  of the last build (section 3.3.19), and tells when that build is old.
- **A place that spinel refuses.** The line is `FILE:LINE: cause`. The
  text of spinel after `: node` is for the developers of spinel, and the
  check drops it.
- **A file that spinel does not read.** A syntax error stops spinel
  before it writes the C. The check prints the output of spinel as it
  is.
- **The parameters and returns with no type.** The check prints their
  count, and `--types` prints each one. A method that spinel makes for
  the table of `--ext-class` is not in the count.
- **The Integers.** A binary of `xpin build` is in promote mode
  (section 3.3.15). In that mode, an Integer of a parameter or a return
  is a boxed value, with a type or with none, and `--warn-widen` tells
  each one. One more run of spinel in raise mode tells the places that
  have no type. The other places of the first run are the Integers, and
  the check counts them apart.
- **`FILE`.** spinel compiles each `FILE` alone, in place of the file of
  `native_root`. It is the check of a file before it goes into the native
  part.
- **The status.** It is 1 when spinel refuses a place or does not read a
  file.

### 3.3.19 The fill of the kernel

The interpreter of a binary calls a method of a native class through the
table of `--ext-class` (section 3.6). The table does not serve each
method: a private method has no row. A method of the top level has no
row either, as the table has the methods of the classes only.

A binary of `xpin build` fills these in. Its interpreter defines each
such method from the source, and runs it on the native object.

- **Fill mode.** Before the main program, the binary reads each file of
  `fx_kernel_sources` once more (`fx_fill_kernel`, `src/load.c`). In fill
  mode, the statements of the top level and of a class body do only
  this (`fx_fill_stmts`, `src/walk.c`):
  - A `class`, a `module` or a `class << self` enters a class that the
    kernel has. Fill mode makes no class.
  - A `def` defines the method when the table does not serve it.
  - `private`, `public`, `protected` and `module_function` take effect,
    with no argument, with a `def`, or with the names of filled methods.
- **What fill mode does not run.** Each other statement has its effect
  in the kernel already: a constant, an `attr_reader`, a `require`, a
  call at the top level. A second run in the interpreter would repeat
  it.
- **What a filled method does.** It calls the native methods of the
  object through the table, and other filled methods. It reads an
  instance variable through the table of the default `inspect`
  (section 5.1).
- **A write of an instance variable.** A variable that the native class
  names is a field of a C type. The interpreter writes the field when
  the value fits that type, and raises for each other value
  (section 5.1). A filled method that writes one is in the list with a
  note. A variable that the native class does not name has no field,
  and the interpreter keeps it (section 5.1).
- **Two copies of a private method.** Native code calls the native
  copy. A filled method calls the copy of the interpreter. The source is
  the same.
- **A method of the top level.** A `def` at the top level of a file of
  the kernel is a C function of the kernel. Fill mode defines it as a
  private method of Object, as CRuby does.
  - The interpreter calls its own copy. Native code calls the native
    copy.
  - The kernel keeps a global variable and an instance variable of the
    top level in C variables. The interpreter has another copy of each.
    Fill mode thus leaves a method that names one, and a call of it in
    the interpreter raises `NoMethodError`.
  - A read of a special global that has its value from the runtime
    (section 3.3.4), such as `$stdout`, is no such name. `$/` is not
    one of them: the interpreter answers its default value.
  - A later `def` of a name takes the place of an earlier one. When fill
    mode leaves the later one, the copy of the earlier one goes too. The
    list has one row for the name, that of the last `def`.
  - The list has a method that fill mode leaves, with a note.
- **The files at run time.** The fill reads the source files, so they
  must be there when the binary runs. A file that is not there is left
  out, and a call of its methods raises `NoMethodError`.
- **The list.** With `FLUXPINEL_FILLS` in the environment, the binary
  prints the filled methods and exits. `xpin build` runs the new binary
  that way and keeps the output in `build/xpin/fills`
  (`lib/fluxpinel/xpin/fills.rb`). It prints the count, and `xpin check`
  prints the list.
- **The cost.** The binary parses the files of the native part at each
  start. A start takes about 4 milliseconds with a native part of two
  small files.
- **`make host`.** A host build of the Makefile has no
  `fx_kernel_sources`, and no fill.

### 3.3.20 xpin init, xpin add, xpin console and xpin bundle

- **`xpin init` and `xpin add`.** The spin of the build kit does the
  work (`lib/fluxpinel/xpin/spin.rb`), so `spin.toml` and `spin.lock`
  are those of spin, and the messages of spin show as they are.
  - `xpin init` runs `spin init`, which writes `spin.toml`. It then adds
    the settings of `[fluxpinel]` as comments. A project with no setting
    is at step 0, so no setting is active.
  - `xpin add NAME` runs `spin add NAME` with the same options
    (`--version`, `--git`, `--ref`, `--path`, `--features`). A package
    of the index needs the network.
- **`xpin console [-- ARG...]`.** It starts IRB in place of the program
  (`lib/fluxpinel/xpin/console.rb`, a subclass of the class of
  `xpin run`). The decision is the one of `xpin run` (section 3.3.16):
  the same check of the binary, the same `on_stale`, the same notice and
  the same build in the background.
  - With a binary that is up to date, IRB runs in the binary (`--irb`),
    and the classes of the native part are native code.
  - In the interpreter, the file of `native_root` loads first (`-r`), so
    the same classes are there as Ruby.
  - `ARG` is an option of IRB.
- **The check.** `test/xpin.rb` runs the three commands. A session of
  IRB reads its lines from stdin there.

`xpin bundle` (`lib/fluxpinel/xpin/bundle.rb`) runs a script in the `ruby`
of `PATH`, which must be CRuby. CRuby's Bundler reads the `Gemfile`, and
the script writes `.bundle/spinel.require` beside it: a line with the
version of the format and the name of the `Gemfile`, then the name, the
groups and the `require:` of each gem. It reads the text of the `Gemfile`
with prism first, and stops at the forms whose gems can change while the
`Gemfile` does not; the check is not complete. `Bundler.require`
(`lib/bundler/setup.rb` and `lib/bundler/require_file.rb`) reads the file.

### 3.3.21 xpin compile

`xpin compile [--with-irb] FILE [-o OUT]` makes one binary from a Ruby
file (`lib/fluxpinel/xpin/compile.rb`). It reads no `spin.toml`: the
program names its files with `require_relative`. Section 3.3.22 has the
option `--select`.

- **spinel first.** The command runs `spinel FILE -o OUT`. When spinel
  makes the binary, the command ends there. The binary is the one of
  spinel, and it has no interpreter.
- **A refused place brings the interpreter.** spinel refuses a place that
  it cannot compile, such as an `eval` of a String, and writes nothing.
  The command shows each refused place and tells that the interpreter
  goes in the binary.
  - The sign of a refused place is a line `spinel: FILE:LINE: ...` on
    the stderr of spinel. The count that spinel writes after the places
    is not the sign: spinel stops with no count at some places.
  - A line `spinel: FILE:LINE: warning: ...` is a warning of spinel and
    not a refused place, with one exception.
  - The exception is the warning `NAME is not supported (raises
    NotImplementedError when reached)` for one of these names: `eval`,
    `instance_eval`, `class_eval`, `module_eval`, `binding`,
    `Kernel#binding`. spinel
    compiles such a place to a raise. The command counts the place as a
    refused place. With `--select`, a `binding` for an ERB has a rule
    ("The rule of `ERB.new(...).result(binding)`" below). Any other
    such place has no rule, and the interpreter then runs all of the
    program.
  - The same warning with another name stays a warning. spinel tells it
    for a place that the program can pass by.
  - A place that ends with `(SyntaxError)` is a syntax error that spinel
    finds after the parse. CRuby does not run such a program, so the
    command fails.
  - Any other failure of spinel is the failure of the command. A syntax
    error and a failure of the C compiler are such failures.
- **A gem of RubyGems.** The command finds the gems that the program
  requires before the run of spinel (`lib/fluxpinel/xpin/gems.rb`).
  - The load graph of spinel names each `require` that spinel does not
    resolve. The command looks for such a name as the interpreter does
    (section 3.3.6): the gem directories, and the newest version that
    has the file.
  - spinel takes the lib directory of each gem with `-I`. The graph then
    has the names that the gem requires, and the search goes on until it
    finds no new directory.
  - A program whose gems spinel compiles is a binary of spinel. The gems
    are a part of that binary.
  - A gem can need its files when the program runs. One sign is an
    `autoload` whose path is no string literal. The other sign is a read
    of the place of the file (`__dir__`, `__FILE__`), as for a data file
    beside lib. spinel compiles such a line, and its binary then needs
    the gem on the machine. For such a gem, a compile with no `--select`
    shows the line, and the interpreter runs all of the program.
  - The table of a binary with the interpreter has each file of the
    directory of a gem, under `/@fluxpinel/gems/GEM-VERSION`. The lib
    directories are in the `$LOAD_PATH` of the binary. `File.open` reads
    a file of the table, so a gem reads a data file of its own.
  - With `--select`, the files of the gems are files of the choice
    (section 3.3.22). A gem that needs its files when the program runs
    goes to the choice too. The interpreter runs the `autoload`, and
    spinel compiles the rest of the gem.
- **The name of the binary.** With no `-o`, it is the name of the file
  with no `.rb`. The command fails before it runs spinel when the binary
  is the Ruby file itself: the binary replaces a file of its name. The
  link writes in a new directory next to the binary, and the binary then
  gets its name in one step. The link thus writes over no other file.
- **The files of the program.** `spinel FILE --dump-load-graph` names
  each file that the program requires. The list comes from the requires
  and not from the calls, so it has a file that only an `eval` uses. The
  files of the libraries of spinel are not in the list.
  - A symbolic link is a limit. The list has the real path of a file,
    and not the path of a link to it. The binary thus has no file at the
    path of the link, and a `require` of that path raises LoadError.
  - A program that goes in a binary requires each file by its real path.
    An executable of `xpin build --executables` has the same limit
    (section 3.3.15).
- **A file outside the binary.** The two binaries differ at a `load` or
  a `require` of a path that is not in the binary. A path from an
  argument is such a path.
  - The binary with the interpreter reads the file of the machine. It
    reads that file at each run, so a change of the file takes effect
    with no build. A program thus takes a script that its user writes.
  - spinel refuses a `load` of a path that the program gets when it
    runs. A program with such a `load` thus has the interpreter.
  - The binary of spinel alone loads no file of the machine. spinel
    compiles a `require` of a path that the program gets when it runs,
    and the binary raises LoadError at that `require`.
- **The table of the binary.** `tools/embed_gen.rb` of the kit writes the
  table of `EMBED=1` (section 3.3.6). The table has the Ruby files of the
  three library directories (`packages`, `builtins` and `lib` of
  `kit.conf`) and the files of the program (`--file PATH FILE`). A file
  of the program is under `/@fluxpinel/app`, at its path from the
  directory that holds each file of the program.
- **The binary.** The C compiler makes it from the source of Fluxpinel
  with the flags of the kit and these macros:
  - `FX_EMBED`, and the three library directories as paths of the table.
  - `FX_PROGRAM`, the path of the main file in the table. The binary
    runs that file. It reads no option, no subcommand, no `RUBYLIB` and
    no gem directory: each argument is in `ARGV`, as in a binary of
    spinel.
  - `FX_PROGRAM_NAME`, the path of the main file as the user gave it.
    `$0` and the `__FILE__` of the main file are that path, so
    `__FILE__ == $0` holds, as in a binary of spinel.
  - No `FX_KIT_CONF`: the binary has no build kit.
- **The differences from a binary of spinel.** `__dir__` is a directory
  of the table (`/@fluxpinel/app/...`), and the `__FILE__` of a required
  file is a path of the table. The interpreter runs all of the program,
  so the speed is the speed of the interpreter (section 3.3.8).
- **The files of the build.** They are in a temporary directory, which
  the command removes. The binary appears under its name when the link
  is done.
- **IRB in the binary.** `--with-irb` puts IRB in the binary with the
  interpreter (`lib/fluxpinel/xpin/irb_libs.rb`).
  - The table has the libraries of IRB too: each Ruby file of irb,
    reline, prism, rdoc and did_you_mean, and the C headers of prism.
    They come from `irb_libs` of `kit.conf`, the directory that
    `make libs` fills. They are under `/@fluxpinel/libs`, in the layout
    of that directory.
  - `FX_IRB_LIBS` names the lib directories of the libraries in the
    table. They are at the end of `$LOAD_PATH`, in the place of the gem
    directories of the build (section 4.2).
  - With `FX_IRB_LIBS`, the binary reads one option. With `--irb` as
    its first argument, it loads its main file one time and then starts
    IRB, as `irb -r ./FILE.rb` does. The binary loads the file by its
    path in the table as it is, so the name of the file needs no `.rb`.
    `$0` is `irb`, so the part of the
    program after a check `__FILE__ == $0` does not run. The arguments
    after `--irb` are options of IRB. Each other command line runs the
    program, as in a binary with no IRB.
  - IRB reads files with the methods of File, and not only with
    `require`. The Ruby library of prism reads its C headers with
    `File.foreach`, and irb looks for its message files with
    `File.readable?`. These methods read a path of the table
    (section 3.3.6).
  - The command fails for a program that spinel compiles. The binary of
    such a program has no interpreter, and IRB needs one. The command
    checks this with a compile of spinel in the temporary directory.
  - `irb --help` fails in such a binary. The help text of irb is not a
    Ruby file, so the table does not have it.
- **The check.** `test/xpin.rb` compiles the programs of
  `test/xpin/compile`, removes the project, and runs each binary in
  another directory. The output of each binary is the output of CRuby.
  A binary with IRB runs a session of IRB that reads no file outside
  the binary.

### 3.3.22 xpin compile --select

`xpin compile --select FILE` gives the interpreter only the places that
spinel refuses. spinel compiles the rest of the program. With no
`--select`, the interpreter runs all of a program that has such a place
(section 3.3.21).

- **One entry.** `Select.run` is the entry of the choice
  (`lib/fluxpinel/xpin/select.rb`). Its input is the program. Its answer
  is one of two:
  - the program that spinel compiled, with the list of the places that
    the interpreter runs
  - no choice, with the reason

  The command knows nothing else of the choice. Another way to choose
  thus takes the place of this one behind the same entry.
- **The way is a rewrite of the source.** The choice changes the source
  before spinel reads it, and spinel itself does not change.
  1. spinel runs on the program and tells the places that it refuses.
  2. Prism parses the file of each place and finds the node.
  3. A rule replaces the text of the node with a call of the interpreter
     (section 3.6.5).
  4. spinel runs again. The rounds end when spinel refuses no place.
     They also end after 8 runs.
- **The parts.** Each part is a file of `lib/fluxpinel/xpin/select`, and
  knows no other part:
  - `refusals.rb` reads the places from the output of spinel.
  - `locate.rb` finds the nodes of a place.
  - `rules.rb` lists the rules. A rule is a file of `rules/`.
  - `eval_with.rb` makes a node into code that the interpreter runs. It
    is the tool of a rule.
  - `consts.rb` adds the statements that give the constants of the
    program to the interpreter.
  - `undefined.rb` gives the interpreter the reads of a constant that
    the program defines nowhere.
  - `stage.rb` holds the files that spinel reads.
  - `Select.run` runs the rounds.
- **The Integer of the interpreter.** The native part of a binary with
  the interpreter has the Integer of the interpreter (`--int-overflow
  promote` of spinel, section 4.3). spinel refuses another set of
  places with that option. Before the choice, the command thus runs
  spinel alone with the option. A program that spinel compiles so has no
  place for the interpreter, and its binary is the one of spinel alone.
- **spinel is the judge.** The choice has no list of what spinel
  compiles. It reads the kind and the name of the node from the line of
  the refusal, such as ``CallNode `load` ``. The number of the node is
  the one of spinel, so the line, the kind and the name find the node.
  Some lines of spinel have no node. The rule of such a line tells the
  kind and the name itself.
- **One node for one refusal.** The line of a refusal has no column, and
  one such line can stand for two refused nodes of a line of the
  program. A line can also have a node of the same kind and name that
  spinel compiles, such as a call of a method `load` of the program. A
  rewrite of that node changes what the program does. The choice thus
  rewrites a line that has one such node only (see "No choice").
- **A rewrite keeps the lines.** The new text of a node has as many
  lines as the node. Each line of a file thus keeps its number in a
  message of spinel and in a backtrace.
- **The rule of `load`.** `load(path)` becomes
  `(::Fluxpinel.load(path); true)`. `Fluxpinel.load` runs the file at
  the top level and reads the path as `load` of the interpreter does. It
  answers the value of the last statement, so the text answers `true`
  itself. The rule leaves these forms:
  - a `load` with a second argument
  - a `load` with a splat or a block
  - a `load` on more than one line
- **A node as code of the interpreter.** `eval_with.rb` replaces a node
  with a call of `Fluxpinel.eval_with` (section 3.6.5). The call has the
  text of the node as a String. This is the call for
  `define_method("#{name}_at") { name }` on line 3 of `module Macros`:

  ```ruby
  ::Fluxpinel.eval_with(self, "Macros", "define_method(...) { name }",
                        ["name"], [name], __FILE__, 3)
  ```

  - The interpreter runs the text with the `self` of the place.
  - The second argument has the classes and the modules around the
    place, the outermost first. The text reads its constants there. For
    a place in `module Inner` in `module Outer`, the argument is
    `"Outer Outer::Inner"`.
  - The text reads the locals of the place that it names. The call
    gives the value of each of them.
  - The last two arguments are the file and the line of the node, for a
    backtrace. The call has the lines of the node.
- **One variable is not on the two sides.** A local goes to the
  interpreter as its value at the call. A block of the text can run
  later, and it then has a local of its own. `eval_with.rb` thus leaves
  a node in these cases:
  - The text writes a local of the place.
  - The code after the node writes such a local. A write in another
    branch of an `if` or of a `case` is no such write.
  - A loop or a block around the node writes such a local again. A
    block with a `redo` and a `begin` with a `retry` are such loops.
  - A block of the place writes such a local.
  - The place gives such a local a Proc or a Method, such as `-> { }`,
    or another local with such a value. The check reads the text of the
    place only. It does not see a Proc that comes through a parameter or
    from a call.
- **The text needs the place.** `eval_with.rb` also leaves a node whose
  text has one of these:
  - a `yield`, or a block parameter of the method
  - a parameter with no name of the block around the node: `_1` or `it`
  - a `super`, a `return`, a `break` or a `next` of the method itself
  - a variable of the last match, such as `$1`
  - a global variable that the two sides do not share (section 3.3.19)
  - a class variable
  - an assignment of an instance variable: the write raises for a
    value that does not fit the field (section 5.1)
  - a `def`, a class body or an assignment of a constant
  - a call of `binding`, `local_variables` or `eval`, with no receiver
    or on `self` or `Kernel`
  - a heredoc, or an argument with no name, such as `...`
  - a place in the body of `class << self`, or in a class with a path
    in the name of an inner class
  - a place in a class body after a `private`, a `protected` or a
    `module_function` with no argument: the method of the text would
    not get that visibility
- **The rule of `define_method`.** spinel refuses a `define_method`
  whose method it does not know when it compiles. A name that the
  program makes when it runs is the first case. The rule gives the call
  to the interpreter with `eval_with.rb`, with its receiver and its
  block.
  - The interpreter defines the method, and the interpreter alone has
    it. Code that the interpreter runs calls the method.
  - The compiled part does not see the method. A call there raises
    `NoMethodError`, or goes to `method_missing`, and so does a `send`.
    `respond_to?` answers false, and `instance_methods` does not list
    the method.
  - When the class has a compiled method with that name, a call in the
    compiled part runs the compiled method, with no error.
  - The command tells that limit on the line of the place.
  - A `send` of the class or the module around the `define_method` asks
    the interpreter first (`select/sends.rb`). spinel refuses no such
    `send`, so the rule of `define_method` names them. They are the
    calls of `send` and `__send__` in a `def` of the class with no
    receiver, to no receiver or to `self`, with a local variable as the
    name.
  - Such a `send(name, a)` becomes
    `(::Fluxpinel.defines?(self, name.to_s) ? ::Fluxpinel.call(self, name.to_s, [a]) : send(name, a))`.
    `Fluxpinel.defines?` tells whether the interpreter runs the method
    itself. The compiled `send` takes any other name, as with no
    rewrite: the interpreter does not reach each method that a compiled
    `send` reaches. A private method is one such method.
  - These sends stay compiled: a `public_send`, a `send` with a block
    or with keywords, a `send` on more than one line or with a heredoc,
    a `send` in the arguments of another one, and a `send` whose name
    is another expression. The command tells the line and the reason
    of each.
  - The rule leaves a `define_method` with no block of its own, such as
    one with `&blk`. Such a body can be a block of the compiled part.
- **The rule of `singleton_class`.** spinel refuses a singleton class
  as an object. Its `docs/limitations.md` has the limit in the
  fundamental ones.
  - The rule is `select/rules/singleton_class.rb`. It takes a
    `singleton_class` with no receiver or with `self`.
  - The rule gives the whole call on the singleton class to the
    interpreter with `eval_with.rb`, for example
    `singleton_class.class_eval do ... end`. The limits of
    `eval_with.rb` apply.
  - A method that the interpreter defines there is one of the
    interpreter alone. The code that the interpreter runs finds it, and
    the compiled part does not.
  - The rule leaves a `singleton_class` that is a value, such as
    `s = singleton_class` or an argument. The compiled part does not
    call the methods of a value of the interpreter.
  - Open problem: spinel compiles
    `singleton_class.define_method(name) { ... }` with a name of the
    run, when no code of the program names a method that the call can
    define. spinel refuses nothing there, so the rule does not start,
    and the compiled part defines a method that the interpreter does
    not see. A file that the program loads then gets `NoMethodError`
    for it.
- **The rule of `include` and `prepend`.** spinel refuses such a call
  in a method body when the run gives the module. It also refuses a
  builtin module and a module with a mixin hook there. Its
  `docs/limitations.md` has no row for the call in a method body. The
  nearest row is the mutation of a class through a receiver
  (`Klass.include(M)`), in the fundamental limits.
  - The rule is `select/rules/mixin.rb`. It takes an `include` or a
    `prepend` with arguments and with no receiver or with `self`.
  - The rule gives the call to the interpreter with `eval_with.rb`.
    The limits of `eval_with.rb` apply.
  - The interpreter alone has the module among the ancestors of the
    class. The code that the interpreter runs finds the methods of the
    module, and the compiled part does not.
  - The compiled part gives these answers, and most of them come with
    no error:
    - A call of a method that the module alone has raises
      `NoMethodError`.
    - A call of a method that the class has too runs the method of the
      class. The method of an included or a prepended module does not
      run.
    - `is_a?`, `include?`, `respond_to?`, `ancestors`, `case` with
      `when` and `Class < Module` answer with no module.
  - The command tells that limit on the line of the place.
  - The module can be one of the compiled part or one of a file that
    the program loads.
  - The rule leaves a call with a constant as an argument, such as
    `include(Comparable)`. spinel refuses that call for a builtin
    module or for a mixin hook. The interpreter does not give a builtin
    module to a class of the compiled part.
  - The rule does not see a builtin module that comes through a
    parameter. The methods of such a module then work on neither side.
  - The rule leaves a call in a `def` of the top level.
  - A program with no `load` and no `autoload` for the interpreter has
    no file that finds the module. The interpreter runs all of such a
    program.
  - A compiled `included` hook runs at the call of the interpreter. A
    hook with `base.extend(...)` or `base.class_eval do ... end` then
    raises an error at the `include`.
  - The rule has no `extend`. spinel refuses an `extend` with another
    text.
- **The rule of `autoload`.** spinel compiles an `autoload` whose path
  the program makes when it runs. The binary of spinel then fails at a
  read of the constant: native code runs no Ruby file. spinel refuses
  no such line, so the build names them itself.
  - The build finds each such line in the files of the gems that the
    program requires (`lib/fluxpinel/xpin/gems.rb`). The sign is a
    second argument that is no string literal.
  - A program with such a line goes to the choice with no run of spinel
    alone. The choice starts with the lines, before the first round.
  - The rule gives the call to the interpreter with `eval_with.rb`. The
    interpreter then has the `autoload`, and it loads the file at the
    first read of the constant.
  - The rule leaves an `autoload` with a string literal as its path.
    spinel resolves such a path when it compiles.
  - The build does not look for such a line in a file of the user.
  - An `autoload` that spinel resolves is no such line, whatever its
    second argument is. `File.expand_path("words/list", __dir__)` is such
    an argument. The load graph has a site for the line, and the file is
    a file of the program.
  - The rule is for a constant with a value of a builtin class, such as
    a Regexp or a String. Such a value is the same on the two sides.
  - A class or a module of the file is one of the interpreter alone. The
    compiled part makes no object of it and calls no method of it.
    spinel warns of some reads of such a class and not of the other
    ones, such as a superclass.
  - The build thus looks at the files that such an `autoload` can load
    (`loaded.rb`). They are the Ruby files of the lib directories of the
    gems that spinel does not compile. The build names the classes and
    modules that those files define and that no compiled file defines.
    A read of such a name in a compiled file ends the choice.
  - Such a definition is a `class`, a `module`, or a constant with a
    value of `Struct.new`, `Class.new`, `Module.new` or `Data.define`.
    A compiled file defines the same class when it has the same path
    from the top level, such as `Words::Base`.
  - A module before the `::` of a path is no such read
    (`Words` in `Words::LIST`). The read of the path goes to the
    interpreter as a whole.
  - The check compares last names. A class of another module with the
    same name thus ends the choice too.
  - A limit stays. The value of a constant of the file can be an object
    of a class of the file. The compiled part reads the constant, and a
    call of a method of the object fails there.
- **The rule of `ERB.new(...).result(binding)`.** spinel compiles a
  `binding` as an object to a raise, with a warning. Its
  `docs/limitations.md` has the limit in the fundamental ones.
  - The rule is `select/rules/erb_binding.rb`. It takes a `binding`
    that is the one argument of `result` or `run`, on an
    `ERB.new(...)` of the same expression.
  - The compiled part makes the Ruby source of the template, with
    `ERB#src` of the erb package of spinel. The interpreter runs one
    `eval` of that source. The text of the place has a
    `require "erb/compiler"`, as `src` needs that file.
  - The template is a String of the run, so the build does not know
    its names. The `eval` gets each local of the place: the locals of
    the method and of the blocks around the place. A local that the
    place writes only after the call is `nil`, as in CRuby.
  - The template has the block of the method of the place, so a
    `yield` of a layout works. The call of the interpreter is
    `Fluxpinel.eval_with_block` (section 3.6.5). The rule gives it a
    Proc that yields: `proc { |*a, **k| yield(*a, **k) }`, or `nil`
    with no block. A place in no `def` has no block.
  - The rule leaves these forms, and the interpreter then runs all of
    the program:
    - a `binding` in a local, or as an argument of another call
    - an ERB in a local (`e.result(binding)`)
    - an `ERB.new` with a `trim_mode` that is not the literal `nil` or
      `"-"`, with keywords that the text does not show, or with more
      than one positional argument (the package has no other mode)
    - a local that is a Method of the compiled part
      (`m = method(:name)`), a local with the name of a reserved word,
      and a local that a loop, a `retry` or a block around the call
      writes after the call
    - a call with a block, or on more than one line
    - a call in the default value of a parameter
    - a place in the body of `class << self`
  - The text calls `::Kernel.eval` and `::Kernel.print`, as the class of
    the place can have a method `eval` or `print`.
  - The template does not have all that a binding of CRuby has. The
    command tells it on the line of the place. These cases give a
    result that is not the result of CRuby, with no error:
    - A write of a local in the template does not change the local of
      the method.
    - `__method__` is `nil`.
    - A global variable of the program is `nil`, but the ones that the
      two parts share (`eval_with.rb`).
    - A block that the method keeps and calls later sees the value of
      a local at the call.
  - These cases stop with an error:
    - `return` (`LocalJumpError`)
    - a class variable (`NameError`)
    - a write of an instance variable that the compiled class names,
      with a value that does not fit the field (`TypeError`, or
      `NotImplementedError` for a field with no write, section 5.1)
    - a call of a private method or a protected method of the class,
      or of a method of the top level, before the first `load` of a
      file (`NoMethodError`). That `load` defines these methods in the
      interpreter (section 3.3.19), and the call then works. A private
      `attr_reader` raises in the 2 cases.
    - a name that is no local and no method (`NoMethodError`, where
      CRuby raises `NameError`)
- **A constant of the interpreter alone.** The code that the
  interpreter runs can define a constant: the file of a `load`, or the
  file of an `autoload`. The compiled part does not have such a
  constant. spinel warns at one read of it
  (`uninitialized constant NAME: defined nowhere in the program`), and
  its binary raises `NameError` at each read.
  - In a program with a place for the interpreter, each read of such a
    constant goes to the interpreter (`undefined.rb`).
    `Words::LIST` becomes
    `::Fluxpinel.eval_with(self, "Scope", "Words::LIST", nil, nil, PATH, LINE)`.
  - The interpreter reads the constant with the classes and modules
    around the place. An `autoload` of the constant runs there. A
    constant that the interpreter does not have raises `NameError`.
  - spinel names the constant as the program names it. The reads are
    the nodes with that text, in each file of the program. A read of a
    constant under such a constant goes to the interpreter as a whole.
  - The rewrite of the reads comes before the rules of a round. A
    refusal can come from such a read, as spinel does not know the type
    of its value. Such a refusal thus waits for the next run.
  - The operand of `defined?` stays as it is. So does the name of a
    class or of a module in its definition.
  - spinel warns in the same way of a constant that the program
    assigns, when it does not know the type of the value.
    `LIST = Words::ALL.sort` is such an assignment, with `Words::ALL` a
    constant of the interpreter alone. spinel then names `LIST`, and the
    interpreter does not have it. A program with such an assignment has
    no choice.
  - A call of `const_get` with the name of such a constant stays in the
    compiled part, and raises `NameError`.
- **The constants.** spinel keeps a constant of the program in a C
  variable, and no table of the kernel names it. The first round with a
  rewrite thus adds a statement after each assignment of a constant
  (`consts.rb`). `LIMIT = 10` becomes
  `LIMIT = 10; ::Fluxpinel.constant(::Object, "LIMIT", LIMIT)`.
  - The call gives the constant to the interpreter (section 3.6.5).
    spinel boxes the value as it knows the constant, so nil stays nil.
    The constant keeps its type in native code.
  - An object is the same object on the two sides.
  - The statement follows `NAME = value` and `NAME ||= value`, at the
    top level or in the body of a class or of a module. In a body, the
    module of the call is `self`.
  - A later statement of the same body can be a loop on the constant
    with a `const_set` in its block (`KINDS.each { ... }`). The
    statement then follows the last such loop. spinel makes the classes
    of such a loop over a Hash literal at compile time, and only when
    nothing takes the Hash before the loop. Until the end of the loop,
    the interpreter does not have the constant.
  - Any other assignment stays as it is, such as one under an `if`. The
    interpreter does not see such a constant, and a read of it there
    raises `NameError`.
  - `Mod::NAME = value` stays as it is too. A statement for it would run
    the text of `Mod` again, which can be a call. It would also read
    `Mod::NAME` from outside of the module, and that read raises
    `NameError` for a private constant.
  - The build does not read the C variable. The name of the variable
    depends on the other constants of the program. Its type does not
    tell nil: the variable of `NONE = nil` is an `sp_int` of 0.
- **No choice.** The binary is the one of a compile with no `--select`,
  and the command tells the reason, in these cases:
  - A place has no rule, or its rule leaves it.
  - The choice does not find the node of a place.
  - The line of a place has two nodes that the rule can take.
  - spinel refuses a place in a file that is not a file of the program.
  - spinel does not keep a constant that the program assigns, as the
    value comes from a constant of the interpreter alone.
  - A compiled file reads a class or a module of a file that an
    `autoload` of a path of the run can load.
  - spinel fails on the rewritten program.
  - A file of the program is not under the directory of the command,
    and is no file of a gem.
  - The path of the main file is not a path from that directory, or it
    has a `..` or a link.
- **The stage.** The choice changes no file of the user. spinel reads the
  program from a directory of the build that has each file at its path
  from the directory of the command (`stage.rb`).
  - A file with a rewritten place is a copy with the new text. A file
    with a statement for a constant is a copy too.
  - A file that requires a copy is a copy too. spinel resolves a
    `require_relative` from the real path of the file that has it, so
    only a copy leads to a copy.
  - Any other file is a link to the file of the user. spinel follows the
    link, so the file keeps its path.
  - The main file is a copy from the start. It gets
    `require "fluxpinel"` before its first statement, on the line of
    that statement.
- **The gems of RubyGems.** The files of the gems that the program
  requires are files of the choice, so a rule takes a place in a gem.
  - The directory of the gem `GEM-VERSION` is `.gems/GEM-VERSION` in the
    stage. spinel takes the lib directories of the stage with `-I`, so a
    require of a name of a gem finds the file of the stage.
  - A file of the user under `.gems` of the directory of the command
    ends the choice.
  - The table of the binary has each file of the directories of the
    gems, and `$LOAD_PATH` has their lib directories, as in a binary
    with no `--select` (section 3.3.21). A file of a gem in the native
    part is loaded from the start: a require of it from the interpreter
    runs nothing.
  - The directories of the build go in `$LOAD_PATH` when the
    interpreter starts (`fx_start_steps`, `src/main.c`). A file that the
    interpreter runs from the top level of the native part thus
    requires a gem. The native part gives the runtime its own
    directories before that, for a require of a name that the program
    makes when it runs.
  - A file of a gem in the native part has its place on the machine of
    the build as `__dir__` and `__FILE__`. A read of a data file by such
    a path reads the disk, and not the table. A path of an `autoload`
    that the gem makes from its place names the disk too. The binary
    thus needs the gem at the same path when it runs. The command tells
    the first such line, and the count of the lines.
  - `--select` thus gives up a property of the binary for such a gem. A
    compile with no `--select` makes a binary that needs no gem on the
    machine: the interpreter runs all of the program, and reads each
    file of the gem from the table (section 3.3.21).
- **The paths of a copy.** spinel makes `__FILE__` and `__dir__` from
  the real path of the file that it reads. A copy thus gets the two as
  text: the path of the file of the user, and its directory
  (`copy.rb`). `__FILE__` of the main file stays, as spinel gives it the
  path of the command line. The text of a copy thus does not have the
  bytes of the file of the user. A file becomes a copy before the choice
  finds a node in it, so the bytes of an edit are those of the copy.
- **A require with a path that spinel computes.** spinel resolves
  `require File.join(__dir__, "b")` when it compiles. In the argument of
  such a require, `__FILE__` and `__dir__` stay in a copy. spinel then
  makes the path from the stage, and reads the file of the stage, which
  can be a copy with a rewrite. The load graph tells which requires
  spinel resolves: a site with a file as its target.
  - A site has a line and no column. A line can also have a require of
    a path that the program makes when it runs, whose argument runs. On
    such a line, the two get their text in each require.
- **The binary.** The program is the kernel of the binary
  (`FX_KERNEL_PROGRAM`, section 3.6.5). The last run of spinel writes
  the C file of the kernel, and the build then goes on as the build of
  a native part does (`lib/fluxpinel/xpin/native_part.rb`).
  - The table has the files of the program as the user wrote them. The
    interpreter reads the source of a native file for the fill
    (section 3.3.19), and it takes a `require` of such a file as done.
  - `FX_PROGRAM_NAME` is the path of the main file as the user gave it.
    It is the `$0` of the code that the interpreter runs. The binary
    has no `FX_PROGRAM`: its interpreter has no main file to run.
  - The binary reads no option, no `RUBYLIB` and no gem directory, as
    the other binaries of `xpin compile`.
- **The limits.** These points differ from CRuby:
  - The two limits of a kernel that is the whole program apply
    (section 3.6.5): a top-level `if __FILE__ == $0` does not run, and
    `$0` is the empty String in native code.
  - A backtrace names a copy that is not the main file by its path in
    the directory of the build. spinel has no option that gives a file
    another name.
  - The interpreter runs its own copy of a method of the top level. It
    has no copy of a method that names a global variable or an instance
    variable of the top level (section 3.3.19).
  - A constant that is a typed container keeps its kind in the
    interpreter (section 3.5).
  - The limits of the boundary apply to the code that the interpreter
    runs (sections 3.6.3 and 3.6.6).
- **`--ext-class A,B`.** The user names the classes of the table of the
  methods that the interpreter calls (section 3.6.6).
  - With no option, the table has all classes. Each public method is
    then a root of the program for spinel. spinel also compiles a method
    that the program does not call, and no rule takes a refusal in such
    a method.
  - With the option, the table has the named classes only. spinel
    compiles a method of another class only when the program calls it.
  - The code that the interpreter runs then calls no method of another
    class of the native part. Such a call raises NoMethodError when the
    binary runs, and `new` of such a class raises NotImplementedError.
    `respond_to?` answers false for such a method. The name of the class
    and the instance variables of its objects stay visible.
  - The build does not choose the list itself. It does not know what
    the code of the interpreter calls, and a wrong list is a failure at
    the run. A program with no option gives the right answer in all
    cases.
  - When the choice ends at a refusal with no rule, the build runs
    spinel once more with the classes and modules around the places for
    the interpreter (`select/table.rb`). When spinel compiles the
    program so, the command tells that list. The list is where the user
    starts, and the user is the judge of it.
  - The command tells no list when the refusal comes before the choice
    has a place for the interpreter. The user can name classes all the
    same.
  - A name takes no `::` at its start, so a class of the top level has
    no name here when a class in a module has the same last name.
  - spinel fails for a name that is no class of the program, and the
    command tells it as the reason for no choice.
- **`--rewritten DIR`.** The stage is the new directory `DIR`, and the
  command leaves it there. The command fails when `DIR` exists.
- **`--dry-run`.** The command stops after the choice and makes no
  binary. The C compiler does not run on the interpreter, so the command
  takes about a second. Its lines are on stdout. The last line tells the
  form of the binary:
  - spinel compiles the program, and the binary has no interpreter. The
    line names `--int-overflow promote` when spinel needs that option.
  - spinel compiles the rest of the program, and the binary has the
    interpreter for the places of the lines before.
  - The interpreter runs all of the program, with the reason.
- **A new rule.** A rule is one file of `rules/` and one row of
  `Rules::ALL`. It reads the node and the file of the node only.
  [guidelines/select.md](guidelines/select.md) gives the steps.
- **The check.** `test/xpin.rb` compiles the programs of
  `test/xpin/select`. Three runs give the same output: the program under
  CRuby, the binary, and the files of `--rewritten` under CRuby with
  `kernel/fluxpinel_cruby.rb`. The third run tells a fault of the rewrite
  from a fault of the binary.

### 3.4 User classes

Spinel compiles each user class to a C struct. The `cls_id` of a class
indexes per-program tables that codegen emits (`sp_class_names[]` and
others). A class that the walker defines has no place in those tables.

Fluxpinel gives walker classes their own object kind (`src/object.c`):

- **Class.** A `FxClass` holds the method table, the singleton method
  table, the entries of its ancestors, the
  constants and the ivar slot names. Its runtime id starts at
  `FX_CLS_BASE` (0x100000), far
  above the ids of AOT classes. A builtin class (Integer, Object,
  StandardError, ...) gets a `FxClass` on first use, with the builtin
  hierarchy, so that a program can reopen it. An alias of a builtin
  method is an entry that calls the builtin method by its name, with the
  visibility that Kernel gives it.
- **Ancestors.** A class or a module keeps a list of entries
  (`FxEntry`): itself, then the modules that it includes. The list of
  the superclass follows it. An `include` or a `prepend` adds the entries
  of the module at that time, with the rule of CRuby
  (`fx_include_module`, `fx_prepend_module`), and an entry keeps its
  place. Thus a module can be in the ancestors two times. A class with a
  prepended module has an entry before the modules and a second entry
  after them, which has the methods. A module keeps the entries that
  stand for it in other lists, so a later `include` or `prepend` into
  the module reaches those lists. A `super` goes on from the entry of
  its method (`fx_find_super`): the frame keeps the entry that a `super`
  found. For a method of a call, it is the first entry of the owner that
  was there at the call.
- **Class methods.** The singleton class of a class (`fx_meta_of`) has
  a list of entries too. Its superclass is the singleton class of the
  superclass, then Class or Module. An `extend` is an `include` into the
  singleton class. An entry of a singleton class reads the singleton
  method table of its class (`fx_entry_table`). The lookup of a class
  method (`fx_find_smethod`) goes along the entries up to the last
  singleton class. A builtin method of Class or Module comes next, then
  a method that the program gives to Class, Module or Object. A `super`
  in a class method goes along all the entries, and stops at Class or
  Module when the builtin class has the method.
- **Object.** A `FxObject` is `{ cls_id, sp_PolyArray *iv }` on the spinel
  heap, allocated with `sp_gc_alloc` and a scan function. It starts with
  the class id, as an AOT object does. An instance of Object (`main`,
  `Object.new`) carries an alias id in the Fluxpinel range, so that the runtime
  sees a user object.
- **Hooks.** The runtime reaches a user object through function pointers.
  Fluxpinel sets `sp_obj_to_s_fn`, `sp_obj_inspect_fn`, `sp_obj_cls_name_fn`,
  `sp_class_is_module_fn`, `sp_user_binop_hook`, `sp_user_coerce_hook`,
  `sp_obj_conv_fn` and others. Thus `puts obj`, `p obj`,
  `[a, b].include?(c)`, `5 * money` and `format("%f", obj)` call the
  methods of the program. `sp_user_exc_to_s_fn` and
  `sp_user_exc_message_fn` do the same for an exception.
- **Reflection.** `respond_to?`, `method_defined?` and a miss of a method
  read a table of the public methods of CRuby (`src/responds.c`).
  `methods`, `public_methods`, `protected_methods` and `private_methods`
  list the methods of the program along the ancestors, then the builtin
  names from that table and the private methods of Kernel.
  `global_variables` lists the special globals that Fluxpinel reads and
  the globals that the program assigned, not in the order of CRuby.
- **Constants.** A bare name looks in the lexical scopes but the top
  level, then in the ancestors of the innermost one, then in Object, then
  in the builtin classes. The lexical scopes of a place are the class
  bodies around it, as in CRuby: the body of `class A::B` does not look
  in `A`. A frame keeps them (`FxNest`). A def, a block and a String of
  an eval have the scopes of the place where they are written. A
  top-level `def` defines a method of Object.
- **Freeze.** `freeze` on an object sets the frozen bit of its heap
  header, and an ivar write to a frozen object raises FrozenError. A class
  keeps its own frozen flag.
- **A subclass of Array, Hash or String.** Its instance is an Array, a
  Hash or a String handle with the class and its ivars after it
  (`FxArraySub`, `FxHashSub`, `FxStrSub`), as spinel lays one out. The
  runtime sees an Array, a Hash or a String, and `sp_bsub_cls_fn` gives it
  the class; the walker finds the class by the scan function of the heap
  object. A call finds the methods of the class first, then the builtin
  ones; `super` reaches those. `dup` and `clone` keep the class, and so do
  `merge` and `compact` of a Hash; `to_a` and `to_h` are plain.
  - A method of String that changes its receiver (`<<`, `upcase!`)
    changes the instance. Any other one answers a plain String, as in
    CRuby, and so do `to_s` and `to_str`.
  - `==`, `!=`, `eql?`, `===` and `<=>` run on a plain String of the
    bytes: the comparisons of the runtime read the class of the receiver.
  - `Class.new(String)` and its kin for Array and Hash make such a class.
- **Marshal.** `Marshal.dump` and `Marshal.load` run the serializer of
  the runtime (`src/marshal.c`). The runtime writes and reads the builtin
  values, and asks its vtable for an object of the program: Fluxpinel
  writes an object as CRuby does (`o`, the class, the ivars that are set),
  an instance of a subclass of Array, Hash or String as `C`, and reads one back
  into an instance of the class by its name. In the host build, the kernel
  fills the vtable for its classes first, and Fluxpinel chains to it. A
  record (Struct, Data), a native object, a Proc and a Binding raise
  TypeError. A depth limit, a proc and `freeze: true` are gaps. The
  runtime writes a Complex with Float parts, so `Complex(1.0, 2.0)` loads
  as `(1+2i)`.
- **Singleton class.** `def obj.m`, `class << obj`, `extend` and
  `define_singleton_method` (including aliases) on a heap value give it a singleton class: an
  anonymous class under its class, in a table keyed by the heap pointer
  (`fx_singleton_of`). The object keeps its class id, so `class`,
  `inspect` and the ivar slots do not change; the lookup of a method of
  a value asks the singleton class first (`fx_lookup_class`), and a call
  node whose receiver has one takes the general path instead of its
  cache. A value with no heap pointer (an Integer, a Symbol, nil) raises
  TypeError, as in CRuby. The runtime does not see the singleton class:
  `p obj` prints as the class does. The singleton class of a class M
  (`M.singleton_class`, `fx_meta_of`) is a marker class: a definition
  through it, and a def in its `class_eval`, go to the class methods of
  M (`smethods`), as `class << self` does, and `instance_methods` lists
  them.
- **Refinements.** `refine C do ... end` in a module makes a refinement: an
  anonymous class under C, whose methods the block defines, kept in the
  module. `using M` makes the refinements of M active in a range of the
  file: from the call to the end of the file, or to the end of the class
  body around it. A call node in that range asks the active refinements
  of a class of its receiver first (`fx_refined_call`); `super` in a
  refined method starts at C. `send`, `respond_to?` and `method` at such
  a node see the refinement, as in CRuby. `Symbol#to_proc` does not. A
  refinement is a Class, not a Refinement; `Module#refinements` and
  `import_methods` are not defined.
- **Gaps.** A semantics that Fluxpinel does not model raises as an
  unsupported node does (`fx_gap`): an instance of a subclass of a
  builtin class other than Object, Exception, Struct, Data, Array, Hash
  and Numeric, an ivar on a builtin value that the runtime keeps no
  identity for (a Thread, a Fiber, a Time), and the reopening of a CRuby
  core class that spinel's class table does not name (Random, Method,
  ...).
- **Ivars of a builtin value.** An Array, a Hash, a String with a handle,
  a Random and a Proc keep their ivars in the map of the runtime
  (`sp_bivar_set`), as in a program that spinel compiles. The map does
  not keep the value alive. `dup`, `clone` and `Hash#merge` copy the
  ivars, and so does `**h` alone into `**k`, an empty h too, except where
  a method that CRuby writes in C is between (`Method#call`,
  `public_send`, `instance_exec`): it drops an empty one. A write to a frozen value (an Integer, a Symbol) raises
  FrozenError.

### 3.4.1 Struct, Data and anonymous classes

- **Record class.** spinel compiles `Struct.new` and `Data.define` to a
  class of the program. Fluxpinel makes a `FxClass` at run time, with the
  members, the kind (Struct or Data) and `keyword_init` (`src/struct.c`).
  The block of `Struct.new` runs as the class body.
- **Members.** An instance keeps each member in an ivar slot whose name
  has no `@`, so `instance_variables` does not list it. An accessor is an
  attr method on that slot. Thus a `def` of the program can replace an
  accessor, and `super` from its `initialize` reaches the builtin one.
- **Data.** `Data.new` turns positional arguments into keywords before it
  calls `initialize`, as CRuby does. A missing keyword raises before an
  unknown one, and the builtin `initialize` freezes the instance.
- **Anonymous class.** `Class.new(Super) { }` and `Module.new { }` run the
  block with the new class as self and as the definee. A class from
  `Class.new` or `Struct.new` takes the name of the first constant that
  holds it. The superclass is a class of the program, Object, BasicObject
  or an exception class. Another builtin class is a gap.

### 3.5 Containers

Spinel has 12 typed containers, for example `sp_IntArray`, `sp_StrIntHash`
and `sp_PolyArray`. The walker creates only the poly forms. A value from AOT
code can hold any of the 12 forms. The walker reads all 12 forms.

- **Hash.** A Hash literal makes an `sp_PolyPolyHash`. Its entries keep the
  insertion order. `Hash.new(v)` sets the default value. `Hash.new { }`
  sets a C default proc that calls the block, and the hash marks the
  `FxProc` through `dproc_self` (`src/hash.c`).
- **Typed Hash.** A method that reads a typed Hash takes a poly copy
  (`sp_poly_as_poly_poly_hash`). `[]=` and `store` put a pair of the
  kinds of the Hash in place (`sp_poly_set_poly`), and a pair of another
  kind raises `TypeError`. Each other method that changes one stops as a
  gap.
- **Array.** Codegen emits most methods of Array at the call site, so the
  table has no wrapper for them. `src/array.c` calls the helpers that the
  AOT code calls on a boxed Array (`sp_poly_sort`, `sp_poly_splice` and
  others). A mutator works on a poly array and writes the result back
  into a typed one (`sp_poly_arr_writeback`).
- **String.** `src/string.c` does the same for String. A mutator reads
  the bytes, calls the C function of the typed String and writes the new
  bytes back into the handle (`sp_poly_str_become`). A bang method with a
  plain form calls the plain form and answers nil when nothing changes.
  A mutator raises `FrozenError` on a frozen String.
- **User objects in an Array.** The helpers reach the program through
  hooks: `sp_obj_cmp_hook` calls `<=>`, and `sp_obj_to_ary_fn`,
  `sp_obj_to_a_fn`, `sp_obj_to_int_fn` and `sp_obj_to_str_fn` call the
  conversion methods.
- **Enumerable.** `src/iter.c` reads a Hash as a sequence of `[key, value]`
  pairs. A block with two parameters spreads each pair. `select`,
  `reject`, `transform_values` and the mutators answer a Hash, so
  `src/hash.c` has them.
- **Keys.** A user object as a key reaches the program through two hooks:
  `sp_obj_hash_hook` calls `hash`, and `sp_obj_eql_hook` calls `eql?`.
  Without these methods, a key compares by identity.
- **Keyword arguments.** `m(a: 1)` passes a Hash as the last argument,
  and the call marks that Hash (`L.kwhash`). A method with keyword
  parameters takes only the marked Hash, so a Hash literal in the last
  place stays positional, as in Ruby 3. The binder binds each keyword and
  puts the rest into `**rest`. A missing or unknown keyword raises
  `ArgumentError`, as CRuby does. A bare `super` passes the keywords
  with their current values.
- **Forwarding.** A call with `*a`, `...` or a keyword Hash of only `**h`
  evaluates its arguments into an Array, since the count is known at run
  time only. An anonymous `*`, `**` or `...` parameter keeps its values
  in two slots of the frame, after the slot of `it`.
- **Write barrier.** The walker stores a pointer into a GC object only
  through a runtime setter, or after `sp_gc_wb`. A young object that an
  old one holds without the barrier is freed by a minor GC. The GC stress
  run showed this with the default proc of `Hash.new { }`.

### 3.6 Boundary to AOT code

Spinel emits a program as a library with `--ext-init NAME`,
`--ext-entry Mod.m,...` and `--ext-class C,...` (with `-c`). The output
has two parts:

- The C file is the **kernel**. It holds the global state of the runtime
  (`ARGV`, the signal state), the symbol table and the class names of the
  program. Its `NAME()` takes the place of `main`.
- The header is the contract for a **host**: C code that calls into the
  kernel. A host is built with `SPINEL_EXT_HOST`, so that `spinel_rt.h`
  declares that global state `extern` and does not define it.

Fluxpinel is the host of use 1. The program that a user compiles is the kernel.
Fluxpinel does not use the header form of a host. `spinel_rt.h` keeps much state
`static` in each TU: the exception stack, the catch and break stacks and
the state of `ensure`. A raise of the kernel jumps to the handlers of the
kernel's TU, so a walker in another TU never catches it. Thus the host
build (`make host`) puts the kernel and Fluxpinel into one TU:

```
src/kernel_prelude.h   spinel_rt.h, with sp_class_to_s renamed
build/host/kernel.c    the kernel (spinel -c --ext-init fx_kernel_init)
build/host/entries.c   the wrappers of the entries (tools/entry_gen.rb)
build/host/ivars.c     the boxes of the ivars (tools/ivar_gen.rb)
src/main.c             Fluxpinel, with FX_KERNEL=fx_kernel_init
```

- **One state.** The walker and the kernel use the same handler stacks,
  the same symbol table and the same heap.
- **The class names.** The runtime names a class value through
  `sp_class_to_s`, and the kernel defines it for its own classes only.
  `kernel_prelude.h` includes `spinel_rt.h` with that name changed to
  `fx_class_to_s_any`. The calls inside the runtime thus go to Fluxpinel,
  which calls the function of the kernel for a class of the kernel.
- **The types.** The struct of each class of the kernel is in the TU, so
  Fluxpinel can read an ivar of an AOT object by its field.
- **The defines.** The kernel gives some defines before its include of
  `spinel_rt.h`, and they change what that header declares. Some depend
  on the program: `SP_TU_REOPENS_BUILTIN_CLASS` for a program that reopens
  `File`, as `File.foreach` does. The build copies them to
  `kernel_defines.h`, and `kernel_prelude.h` includes that file, so both
  sides see one `spinel_rt.h`.

A script reaches the kernel in two ways: the entries, and the methods of
the classes. Both are flags of spinel, with no change to it.

### 3.6.1 The classes and the objects

Each class of the kernel is a `FxClass` with the id of the kernel
(`fx_host_init` in `src/host.c`). A constant of the script names the
class, and an AOT object has it as its class. A script reads the ivars of
an AOT object (section 5.1).

### 3.6.2 The entries

`--ext-entry Mod.m,...` exports each method as a C function with typed
parameters, for example `sp_App_s_add`. A kernel can have no entry:
`make host` with no `KERNEL_ENTRIES` passes no `--ext-entry`. A script
then calls the methods of the table only (section 3.6.3).

- **The parameters.** A parameter with no caller in the program is an
  `sp_RbVal`. A caller in the program narrows the parameter to its type
  (`sp_int`). An `untyped` parameter in RBS keeps the `sp_RbVal` slot.
  An entry that only a script calls types its parameters with inline RBS
  (`#: (Array[Integer], String) -> Array[Integer]`). Otherwise each
  operation on a parameter goes through the poly dispatch.
- **The results.** An entry answers a C type: `sp_RbVal`, `sp_int`,
  `sp_float`, `sp_sym`, `const char *`, an Array, or a pointer to an
  object of the program. An object starts with its `cls_id`, so the host
  boxes it as an `sp_RbVal`.
- **The wrappers.** `tools/entry_gen.rb` reads the header and writes a
  wrapper for each entry (`entries.c`). The wrapper converts each argument
  to the C type of its parameter and boxes the result. An entry is a
  singleton method of its module (`FX_M_ENTRY`).
- **The checks of a wrapper.** A value of a wrong kind raises `TypeError`
  before the entry reads it.
  - An Array of the kind of the parameter (an Array of Integer that an
    entry answered) passes as it is. Any other Array passes as a copy of
    that kind.
  - A Hash must be of the kind of the parameter. A Hash parameter whose
    values are of any kind takes a copy of any Hash.
  - A String of either form passes: the handle as it is, and the literal
    form (the String of `Symbol#to_s`) as a handle of its own.
  - An object must be of the class of the parameter or of a class under
    it. The wrapper reads the class id from the kernel, where each
    constructor sets it. nil does not pass: the header does not say
    whether the parameter takes nil.

### 3.6.3 The methods of the classes

`--ext-class C,...` (or `all`) exports the public methods of the classes
by name. `make host` passes `KERNEL_EXT_CLASS`, which is `all` by default.

- **The table.** spinel writes a table for each class
  (`sp_ext_methods`): a row for each method of a `def` or a `def self.`,
  for an inherited one too, and for each `attr_*` reader and writer.
  `docs/spin.md` of spinel has the rules. These rows matter to a script:
  - A method with optional or rest parameters has a row for each count
    of arguments.
  - A method that takes a block has its rows twice: with the block and
    with none.
  - `new` has a row for each count of arguments that the `initialize` of
    the class takes.
- **The names.** The table has no row for some methods, for example a
  private one. A second list (`sp_ext_names`) has the name of each method
  that the program itself wrote, with the class that has it. It has no
  function to call. Fluxpinel reads it when a script defines a method
  (section 5.1).
- **The methods in Fluxpinel.** At its start, Fluxpinel makes each row a
  method of the `FxClass` of its class (`FX_M_EXTM`). A class defines the
  rows that it owns, and its ancestors give the inherited ones. The rows
  of one name are one method, whose arity is the one that `Method#arity`
  counts. An entry of the same name keeps its wrapper.
- **A call.** A call goes to `sp_ext_send` of the kernel
  (`fx_extm_invoke`). The thunk of the row converts the receiver and the
  arguments. It raises `ArgumentError` for a count that no row takes, and
  `TypeError` for a value of a wrong kind.
- **Keywords.** A call with keywords goes to `sp_ext_send_kw`, which
  takes the keywords as one Hash. The kernel binds them, and raises
  `ArgumentError` for a missing or an unknown keyword. The Makefile sets
  `FX_EXT_KW` when spinel has that function.
- **A `Struct` and a `Data`.** Their own methods (`to_h`, `[]`, `==`,
  `members`, `with`, ...) have no row. `sp_ext_record_of` gives the
  members of such a class, and the walker answers the methods from them,
  as it does for a record of a script (`src/struct.c`). `with` of a `Data`
  whose `initialize` the program defines raises `NotImplementedError`. The
  Makefile sets `FX_EXT_RECORD` when spinel has that function.
- **`new`.** `new` of a class of the kernel is a singleton method of the
  table, so a script makes an object of the kernel. `Method#arity` of it
  is -1, as `Class#new` has in CRuby. A class with no row of `new`
  (`docs/spin.md` of spinel names them) and `allocate` raise
  `NotImplementedError`. A class of the script under a class of the
  kernel inherits the methods and has no row, so a call of one is a gap.
- **A block.** A script passes a block to a method that takes one (the
  rows of `block` 1). The kernel gets a Proc of the runtime, and the Proc
  yields to the block under the walker lock (`fx_extm_invoke_block`).
  - A `break` in the block, or a `return` of the method around the call,
    leaves the frames of the kernel through a break scope of the runtime
    (`sp_brk_push`). The `ensure` clauses of the kernel run on the way.
  - A `throw` and a raise in the block pass the kernel in the same way.
  - A block that the kernel keeps can run after the call. A `break` in
    it then raises `LocalJumpError`, as in CRuby.
  - A method that takes no block does not use the block.
- **A Proc as a plain argument.** A script passes a Proc to a method of
  the kernel, and the kernel calls it. Each Proc of Fluxpinel has the
  `fn` of a Proc of the runtime (`fx_proc_fn`, `src/walk.c`). The
  function reads the arguments of the call from the boxed channel of
  the runtime, runs the Proc under the walker lock, and gives the answer
  back in the channel.
  - A call with more arguments than the slots of the channel passes them
    all: the function reads the wide store of the call.
  - The kernel can call the Proc with a block (`pr.call(v) { }`). The
    block is the block of the Proc: a block of C that calls the Proc of
    the runtime with the walker lock given up (`fx_native_block_step`).
  - A raise and a `throw` in the Proc pass the kernel.
  - A `break` or a `return` of a Proc that is no lambda raises
    `LocalJumpError`: the call has no break scope. CRuby raises the same
    for the `break`. For the `return`, CRuby ends the method that made
    the Proc while that method runs.
- **A Proc that the kernel made.** A method of the kernel answers a Proc
  of its own, also inside an Array or a Hash. Such a Proc has no block
  of the walker. `fx_proc_in` (`src/walk.c`) makes a Proc of Fluxpinel
  for it at the place that uses it as a Proc:
  - a method of Proc
  - `&pr`
  - a body of `define_method`
  - `default_proc=`
  - `trap`

  The block of the new Proc calls the Proc of the kernel
  (`fx_native_block_step`). When the Proc carried a block of the script
  into the kernel, `fx_proc_in` answers the Proc of that block.
  - Each use makes a Proc of its own. `==` takes it for the Proc of the
    kernel, and `equal?` does not. A block of the script that comes
    back from the kernel is not `==` to the Proc that the script
    passed.
  - `arity`, `lambda?` and `parameters` answer those of the Proc of the
    kernel. `source_location` answers nil, `binding` raises, and the new
    Proc is not frozen when the Proc of the kernel is.
  - The Proc of the kernel does not get the block of a call
    (`pr.call(v) { }`): its block parameter is nil.
  - `instance_exec`, `instance_eval`, a method of `define_method` and
    the block of `Class.new` or `Struct.new` run a Proc with another
    self. The compiler marks a Proc that takes another self, and the
    runtime binds it (`sp_ie_bind`). A Proc with no mark raises
    `NotImplementedError`, also when its block reads no self. The
    kernel of a program gives a mark only to a Proc that its own
    `instance_exec` can reach, so most calls raise.
  - A Proc with a mark takes an object of the kernel as its self. Any
    other self raises `NotImplementedError`: an object or a class of
    the script, and a value of a builtin class. The kernel does not
    read the instance variables of such a self.

### 3.6.4 The state that both sides share

- **Exceptions.** A raise of the kernel reaches a rescue of a script, and
  the reverse, through the one exception stack. A `throw` reaches its
  `catch` across the frames of the other side too. (For a host in a TU of
  its own, the header has `NAME_try(fn, ctx, &cls, &msg)`, which runs `fn`
  under a rescue handler. Fluxpinel does not use it.)
- **The walker lock.** The kernel runs without the walker lock: a call of
  an entry or of a method of the table gives the lock up, and a call of
  the kernel into Fluxpinel takes it (section 3.3.5). The kernel thus
  calls Fluxpinel from any of its threads.
- **The hooks.** The kernel sets the hooks of the runtime (`sp_obj_inspect_fn`,
  `sp_obj_cmp_hook` and their kin) to the functions that know its classes.
  Fluxpinel keeps each hook of the kernel and sets its own. The hook of Fluxpinel
  handles a class of Fluxpinel (`cls_id >= FX_CLS_BASE`) and calls the hook
  of the kernel for a class of the kernel (`0 <= cls_id < FX_CLS_BASE`).
  The text of a class (`sp_class_display_fn`) and the name of a class that
  Marshal writes or looks up (`cls_name`, `cls_of_name`) work the same way:
  the kernel answers for its own classes, those that it makes at run time
  too, and Fluxpinel for the classes of a script.
  For a comparison and a binary operator on an object of the kernel, the
  hook of Fluxpinel first asks the operator that a script defines on the
  class. It calls the hook of the kernel when the script defines none.
  With no kernel, the kept hooks are NULL, so one source serves both
  builds.

### 3.6.5 From the kernel to a script

The other direction is AOT to walker. A `native_func` of spinel binds a
method of a module to a C function by its name, and an `:any` argument or
result is an `sp_RbVal` as it is. AOT code thus calls a C function of Fluxpinel
in the same TU, with no change to spinel. `kernel/fluxpinel.rb` declares these
functions (`src/host.c`), and a kernel does `require_relative` of it:

- `Fluxpinel.load(path)` runs a Ruby file at the top level and answers the
  value of its last statement.
- `Fluxpinel.eval(src)` does the same for a String.
- `Fluxpinel.call(obj, name, args)` calls a method of a value of Fluxpinel. The poly
  dispatch of AOT code does not know the classes of Fluxpinel.
- `Fluxpinel.defines?(obj, name)` tells whether Fluxpinel runs the
  method `name` of `obj` itself. `obj` is an object of a class of the
  kernel. The method is a `def` or a `define_method` of code that
  Fluxpinel ran, in a class other than `Object`. A compiled `send` does
  not see such a method (section 3.3.22).
- `Fluxpinel.constant(mod, name, value)` gives a constant of the module
  `mod` to Fluxpinel. A constant of the kernel is a C variable, and
  Fluxpinel reads none of them (section 3.3.22).
- `Fluxpinel.eval_with(recv, scope, src, names, values, path, line)`
  runs the String `src` as code at a place of the kernel.
  - `self` is `recv`.
  - `scope` has the paths from the top level of the classes and modules
    around the place, the outermost first, such as `"A A::B"`. The last
    one is the lexical class. The code reads its constants in each of
    them. A `def` of the code makes a public method of the lexical
    class, as a `def` in a method body does.
  - `names` and `values` are two Arrays: the names of the locals of the
    place, and their values at the call. The code reads those locals. A
    write of one of them stays in the code.
  - `path` and `line` name the place in a backtrace.
  - Each call parses the String again, as `eval` does.
- `Fluxpinel.eval_with_block(recv, scope, src, names, values, path,
  line, block)` does the same, and the code has a block. `block` is a
  Proc or `nil`. A `yield` of the code calls the Proc, and
  `block_given?` tells whether it is there. The Proc can be one of
  compiled code or one of a script.
- `Fluxpinel.session` and `Fluxpinel.feed(session, line)` run a console
  session (section 5.1).

A Proc or a block of a script can end a run of `load`, `eval`, `call`,
`eval_with` or `eval_with_block` with a jump: a `return` from the method of the script
that made it, or a `break` from the call that passed the block. The
frames of the kernel are between the run and the place where the jump
ends.

- Each call of a method of the kernel from a script runs in a break
  scope of the runtime (`fx_extm_invoke_landed`, `src/host.c`). The
  call has a landing (`FxLand`): the depth of the frame stack of the
  walker, and the jump that breaks to the scope. The value of the scope
  has a mark with the address of the landing.
- At the end of the run, the function of the API gives the jump to the
  innermost landing and breaks to its scope (`fx_api_jump`). The
  `ensure` clauses of the kernel run, and the code of the kernel after
  the call does not. The walker goes on with the jump at the call.
- An `ensure` clause of the kernel can end the jump (a `return`, a
  raise), and it can run a script with a jump of its own. The break
  writes its value over the mark, so a second jump to the same call
  finds no landing while the first is on its way. Such a jump raises
  `LocalJumpError`.
- A `throw` out of a method of the kernel leaves the scope of its call.
  The landing of `catch` drops it (`fx_catch`, `src/walk.c`).
- The break is safe only when no frame of the walker is between the
  scope and the run. The depth in the landing tells this. An entry and a
  Proc of the kernel start the kernel with no such scope. When the
  depths differ, or when no scope has the mark, the call raises
  `LocalJumpError`.
- A Proc of a script that the kernel calls directly does not use the
  scope: its `return` raises `LocalJumpError` (section 3.6.3).

Fluxpinel starts after the top level of the kernel. A call of one of these
functions from the top level or from a class body of the kernel starts
Fluxpinel at that call (`fx_start`, `src/main.c`). Threads of the kernel can
make the first call at the same time. One thread runs the start, and each
other thread waits for the end of the start.

With `KERNEL_PROGRAM=1`, the kernel is the whole program: the binary runs
the top level of the kernel with `ARGV`, and it runs no script and calls no
entry. spinel compiles the kernel as a library (`--ext-init`), so two points
differ from CRuby:

- spinel drops a top-level `if __FILE__ == $0` statement of the kernel. The
  body of the statement does not run.
- `$0` is the empty String in the kernel.

`kernel/fluxpinel_cruby.rb` gives the same functions under CRuby, so the
same program runs there for the answer of a test.

### 3.6.6 Limits of the exports

- A private method has no row in the table, and a method of the top
  level has none either. A binary of `xpin build` fills such a method in
  from its source (section 3.3.19).
- `--ext-class all` makes each public method a root of the program.
  spinel can then refuse a program that it compiles with no flag. Name
  the classes in that case (`KERNEL_EXT_CLASS` of `make host`,
  `--ext-class` of `xpin compile --select`).
- The kernel names only its own classes in `sp_class_to_s`.
  `kernel_prelude.h` works around this.
- For a builtin class that the kernel reopens (`class Object`),
  Fluxpinel uses its own class of that name. Fluxpinel reads a constant
  that the kernel gives it with `Fluxpinel.constant`. Fluxpinel does not
  read the rows of a method that the kernel adds to the builtin class. A
  call of such a method from Fluxpinel raises NoMethodError.
- A script does not replace or hide a method of the kernel, or a builtin
  method: the change is an error (section 5.1). This is so for the methods
  that CRuby lets a program replace too: `Warning.warn`, `Process._fork`
  and `Kernel#require`. A gem that replaces one of them (zeitwerk and
  RubyGems replace `require`) does not load as a script of a program with
  a kernel.
- AOT code that gets an object of a class of the script under String or
  Array calls the builtin method, not the one of the class (`class Title <
  String; def upcase`). It does not call the `method_missing` of a class of
  the script either.

## 4. Use 2: oracle

The oracle runs one program three ways and compares the output.

| CRuby vs Fluxpinel | Fluxpinel vs AOT | Probable cause |
|---|---|---|
| same | same | no defect |
| same | differ | spinel analysis or codegen |
| differ | same | spinel runtime builtin |
| differ | differ | Fluxpinel, or more than one cause |

The test programs come from the spinel test suite. The harness also reports
each program that Fluxpinel cannot run. That list measures the coverage of Fluxpinel.

`spinel bisect` searches the optimization decisions inside one compile.
The oracle sits outside that: it gives a result with no decisions at all.

### 4.1 The harness

`make oracle` runs `tools/oracle.rb` on `$(SPINEL)/test/*.rb`.

- The CRuby answer is the `.expected` file of each test. Spinel snapshots it
  from CRuby. A test marked `# spinel: not-cruby` records the answer of
  spinel instead, and the oracle skips it.
- Fluxpinel runs first. Spinel compiles a test only when Fluxpinel runs it, so a run
  of the whole corpus costs little while the coverage of Fluxpinel is low.
- The harness compares stdout. It does not compare stderr or the exit
  status, as `.expected` holds stdout only.
- `FX_TRACE_MISSING=1` makes Fluxpinel report a missing builtin method. The
  harness then counts the test as a gap of Fluxpinel, not as a wrong answer.
- The report (`build/oracle/report.md`) names the spinel commit of the tree
  and of the Fluxpinel build. It warns when they differ.

Classes beyond the table above: `fx_only` (spinel refuses the program,
Fluxpinel gives the CRuby answer), `fx_unsupported`, `fx_missing` and
`fx_crash`.

A syntax or a call that Fluxpinel does not have raises
`NotImplementedError` (`fx_unsupported`, `fx_gap`), which the program can
rescue. An uncaught one ends the program with status 1, and the oracle
reads its message. A line of a session shows the error, and the program
runs on.

Most of the time of the oracle goes to the compile of each test by spinel
and the C compiler. `make agree` and `make regress` skip this part:

- `make agree` writes `tools/oracle_agree.txt`. The file names the tests
  that Fluxpinel answers right. The run is Fluxpinel only, on all the
  tests, and takes about a minute.
- `make regress` runs only these tests, under Fluxpinel only. It fails when
  a test no longer gives the CRuby answer.
- The run takes about 10 seconds, so it can follow each change of spinel.
- The oracle runs each test with `TZ=UTC`, so the time zone of the
  machine does not change an answer or the list.

The programs that spinel refuses have a list of their own. A program
that spinel refuses is a program that the interpreter runs in place of
spinel, so the list tells which refusals the interpreter covers.

- **The programs.** They are the files of `test/reject` of spinel. spinel
  refuses each one at compile time, and `tools/refusals.sh` of spinel
  keeps that so.
- **The answer.** It is the stdout and the exit status of a program. Most
  of these programs have no `.expected` file, so `tools/reject.rb` runs
  CRuby for the answer, with `--enable-frozen-string-literal`. CRuby and
  Fluxpinel run with `TZ=UTC`, so the time zone of the machine does not
  change an answer.
- **The list.** `make agree` writes `tools/reject_agree.txt`: the names of
  the programs that Fluxpinel answers as CRuby does. `make regress` runs
  only these programs and fails when one no longer gives the CRuby
  answer.
- **The programs that are not stable.** `tools/reject_unstable.tsv` names
  them with the reason. The tool does not run them.

The same programs are the material for the rules of the choice of the
build (section 3.3.22). `make select-agree` runs `xpin compile --select`
on each one (`tools/select_agree.rb`). The tool reads the command and the
binary only, so another way of the choice gets the same counts.

- **The form.** `--dry-run` tells the form of the binary of each program,
  with no build. This step takes seconds.
- **The build.** A program that spinel compiles with the interpreter for
  some places gets a build. Its binary runs against CRuby, as
  `tools/reject.rb` does it. The interpreter runs all of each other
  program, and `tools/reject_agree.txt` covers that.
- **The list.** `make select-agree` writes `tools/select_agree.txt`: the
  names of the built programs that give the CRuby answer, each with the
  count of its places.
- **The reasons.** `build/select-agree/reasons.tsv` counts the programs
  for each reason that ends the choice.
- **The time.** Each build runs the C compiler on the interpreter. `make
  test` and the CI thus do not run this target.

### 4.2 The libraries of IRB

IRB, Reline, rdoc, did_you_mean and the Ruby library of prism are pure
Ruby. Fluxpinel runs a copy of each at a fixed version, and reads no file
of a CRuby.

- **The versions.** `IRB_LIBS` names irb, reline, rdoc and did_you_mean:
  the version of each and the SHA-256 of its `.gem` file. `make libs`
  (`tools/fetch_libs.rb`) fetches each file from rubygems.org into
  `deps/libs`. It stops when a checksum is not the one of `IRB_LIBS`.
- **prism.** spinel fetches the whole gem of prism into `vendor/prism`.
  Fluxpinel compiles the C library of that directory into
  `build/libprism.a` and links it. `make libs` copies `lib` and `include`
  of that directory to `deps/libs/prism`. The Ruby library and the C
  library are then one version at each commit.
- **The archive of spinel is not enough.** The `libprism.a` of spinel
  leaves out the serialization functions (`pm_serialize_*`). The Ruby
  library of prism calls them, so Fluxpinel builds an archive of its own
  with all functions.
- **One copy of the parser.** `patches/prism_ffi.patch` changes
  `lib/prism/ffi.rb` of the copy. The file then reads the C functions of
  prism from the process that runs it (`FFI::CURRENT_PROCESS`), not from
  a shared library. The binary exports these functions.
- **The load path.** `tools/gem_dirs.rb` writes the lib directories of
  the five libraries to `build/gem_dirs.h`. Every program has them at the
  end of `$LOAD_PATH`. `GEM_DIRS_FIRST` names directories that come
  before them.

Three checks keep IRB right on Fluxpinel.

- **The gem oracle.** `make gem-oracle` runs `tools/gem_oracle.rb`. It
  loads each entry file of the packages of spinel, and each file of
  reline, irb, prism and rdoc in `deps/libs`, under Fluxpinel. A file
  that CRuby cannot load alone is skipped. The report
  (`build/gem_oracle/report.md`) gives the first failure of each item, and
  groups the failures by reason.
- **The sessions.** A file that loads can still give a wrong answer. `make
  test` runs `test/irb.rb`: each session in `test/irb` is the input of an
  IRB with no terminal. The test runs it under CRuby and under
  `fluxpinel --irb`, with the files of `deps/libs` on the two sides (prism
  is the one of CRuby on its side), and compares the output. It reads an
  address and a measured time as equal, and drops each line of a
  backtrace after the first. A session holds only the lines that give the
  same output.
- **The terminal.** A session with no terminal does not use the line
  editor of Reline. `make test` also runs `test/irb_tty.rb`, which starts
  `fluxpinel --irb` on a pseudo terminal and types as a user does. It
  checks the prompt, a def of three lines, the completion of Tab, Ctrl-C,
  the history of the up arrow, an error and `exit`. It waits for a text
  on the screen at each step, and does not compare with CRuby: the two
  draw the same screen with different sequences.

### 4.3 The overflow mode

The oracle runs Fluxpinel and AOT in promote mode. Spinel's raise mode is not a
property of the runtime alone: the analysis still promotes an Integer where
it sees growth, for example `10 ** 30`. A walker has no analysis, so it
cannot make the same choice. In raise mode, 56 tests that Fluxpinel ran gave
`RangeError` where AOT gave a Bignum.

Spinel runs a test with no `promote_` in its name in raise mode only. The
oracle runs these tests in promote mode too. `tools/oracle_known.tsv` lists
the tests whose `.expected` holds only in raise mode.

Fluxpinel alone is built in promote mode by default (`INT_OVERFLOW`), so
`build/fluxpinel` is the binary of the oracle. No code of spinel is in
that binary, and the walker holds each value in a box: a Bignum can go
where an Integer goes. A host build is different. The mode is a macro of
`spinel_rt.h`, and Fluxpinel and the kernel are one TU, so they have one
mode (`HOST_INT_OVERFLOW`). The C code of the kernel also has the shape
of its mode: in raise mode, a local of spinel is a machine integer with no
room for a Bignum. The default there is promote. A binary of `xpin build`
is a host build in promote mode (section 3.3.15), and `make test-host`
runs the tests in that mode. `make host HOST_INT_OVERFLOW=RAISE` gives a
host build in raise mode, the default of spinel.

### 4.4 A defect only Fluxpinel reaches

Fluxpinel holds every value in a box, and calls the functions of the
runtime for a boxed value. Code that spinel compiles holds most values in
a typed form, and reaches those functions less. A defect in such a
function can show in Fluxpinel only.

Fluxpinel does not work around such a defect, as the oracle must show it.
`tools/oracle_known.tsv` lists the known differences. The oracle counts a
listed test as `known` while it differs, and as `known_fixed` when it
agrees again, so that the line can go. The oracle fails when Fluxpinel and
AOT differ on a test that the list does not name.

Some tests of spinel count the collections of its collector. Fluxpinel
allocates more than compiled code does, and a few live objects more at the
start move such a count. `tools/oracle_unstable.tsv` lists these tests, and
the oracle does not run them.

Thus a difference in the `fx_differs` class is not always a defect of
Fluxpinel. Fluxpinel holds every value in its most general form, and a runtime path
for that form can have a defect that the specialized AOT code never
reaches.

## 5. Use 1: dynamic layer

The three forms need different amounts from spinel. Each form builds on
the one before it.

| Form | Direction | Change to spinel |
|---|---|---|
| Scripts and the console | AOT calls Fluxpinel; Fluxpinel calls the entries and the methods of the classes | none |
| eval | AOT calls Fluxpinel with a String | none with no binding; a change for a binding |
| Dynamic dispatch (not implemented) | AOT hands an unresolved call to Fluxpinel | a change to the analysis |

Requirements for all forms:

- **One walker lock.** The walker is not shared between OS threads
  (section 3.3.5). AOT code on more than one thread calls Fluxpinel under one
  lock, which Fluxpinel takes itself.
- **Speed.** The walker is slower than CRuby (sections 3.3.8 and 6).
  Fluxpinel is for the glue of a program, not for its hot paths.
- **The same semantics.** A value has the same builtin methods in Fluxpinel and
  in AOT code. A generated wrapper calls the runtime function of the AOT
  code. A hand-written method can differ (section 3.2.1). The oracle
  (section 4) checks both where a spinel test covers them.

### 5.1 Scripts and the console

The AOT program loads a Ruby file with `Fluxpinel.load` (section 3.6). The
script calls the entries of the program and gets AOT objects as values.
It calls the methods of those objects by name, passes a block to them, and
makes an object with `new` (section 3.6.3). The program calls a method of
the script with `Fluxpinel.call`.

The console is a session of the walker (`src/console.c`). The AOT program
owns the socket, and gives each line to the session.

- `Fluxpinel.session` makes a session. `Fluxpinel.feed(session, line)`
  adds the line to the piece, and answers the reply and the next prompt.
- A piece runs when prism parses it with no error. A piece is incomplete
  when an error is at its end or names a missing close (`*_term`, `*_eof`),
  and no stray token comes before its end. Then the session waits for more
  lines. Any other error is a syntax error.
- Each piece runs in a new frame whose parent is the frame of the piece
  before. The session keeps these frames on the heap. prism gets their
  names as the scopes around the piece, so a later piece reads an earlier
  local as a local of an outer scope. A Proc of an earlier piece thus sees
  a later write to its locals. The first frame holds `_`.
- The session catches an exception of a piece and answers it. A
  SystemExit (`exit`, `abort`) closes the session: `feed` answers nil from
  then on, and the AOT program closes the socket. The program runs on. A
  throw goes on.
- `puts` in a piece writes to the stdout of the process, not to the
  socket.
- `fluxpinel --console` runs a session on stdin. `kernel/fluxpinel_cruby.rb`
  gives the same session under CRuby, and `test/console.rb` compares the
  two.
- `--irb` and `--irb-port PORT` run IRB (section 4.2) in place of
  this console: on the terminal, or on each telnet connection to the
  running program (`lib/fluxpinel/remote_irb.rb`, and the README).

- **Object layout.** A script reads the ivars of an AOT object with
  `instance_variable_get` and `instance_variables`.
  - spinel writes a table for the default `inspect` into the kernel
    (`sp_insp_tab`). The table gives the field, the nil byte and the kind
    of each ivar. The table is in the TU of the host build (section 3.6).
  - `tools/ivar_gen.rb` writes a box for each kind (`ivars.c`). A scalar
    kind takes the box from the `inspect` function of the kind. A
    container kind takes the box from the C type of its field.
  - An ivar that the object has not set reads as nil, as in CRuby.
  - A class that defines its own `inspect` has no row, so its ivars are a
    gap.
  - A script writes an ivar with a field when the value fits the C type
    of the field (`fx_kernel_ivar_put`, `src/object.c`). The write has
    the store and the write barrier of the compiled code.
    `tools/ivar_gen.rb` writes the function of each kind from a fixed
    list of kinds.
    - The kinds with a write are a String, an Integer, a Float, a
      Symbol, a Boolean, a field of any value, and an object of a class
      with no subclass in use.
    - A value of another class raises `TypeError`. The write has no
      conversion: an Integer does not go to a Float field.
    - nil goes to an Integer or a Float field that has a nil byte, and
      to a field of any value. For a String or an object field it
      raises `TypeError`. The compiled code calls a method on a pointer
      that it holds as never nil with no test, and the table does not
      tell which pointer that is (matz/spinel#22054).
    - A field of any value takes each value. The compiled code tests
      the class of such a value at each use. A field that the compiled
      code fills with objects of 2 classes only has a closed list of
      classes: a call on an object of a third class raises
      `NoMethodError`.
    - These writes raise `NotImplementedError`:
      - an Array, a Hash, and an object of a class with subclasses in
        use
      - in most classes, a write of an ivar that `initialize` does not
        always set, while the object does not have it yet. The object
        keeps the order of the first writes, and the table has no way
        to it.
    - In a class with one ivar, a write of nil can make the ivar not
      set: `instance_variables` and `defined?` then leave it out.
  - An ivar that the kernel does not name has no field. A script writes
    such an ivar, for example `@user ||= find_user` in a method of a
    loaded file. The ivar lives in the table of the object in the
    runtime (`sp_bivar_set`), which the collector marks while the
    object lives.
  - For a script, `instance_variables` lists such an ivar after the
    fields, and `dup` and `clone` keep it.
  - AOT code does not see such an ivar, and gives no error. These
    places of AOT code answer with no such ivar:
    - `instance_variables`, `instance_variable_get` and
      `instance_variable_defined?`
    - `inspect`
    - a copy by `dup` or `clone`, and a copy through Marshal
  - AOT code of a kernel with a computed `instance_variable_set` of its
    own reads the table, and sees such an ivar in each of these places.
- **Redefinition.** AOT code calls a method of the kernel directly, or has
  the body of the method in place of the call. It keeps the old method when
  a script changes the method. Thus the change is an error
  (`fx_redefines_compiled`, `src/host.c`): `NotImplementedError`, with the
  message "cannot redefine Item#own: Item is compiled, and compiled code
  keeps the old method".
  - These changes ask, when a script makes one on a class or a module of
    the kernel, or on one object of such a class:
    - `def`, `define_method`, `define_singleton_method`, `attr_*` and
      `alias`
    - `undef` and `remove_method`
    - `prepend`, `include` and `extend`: each method of the module counts,
      also a method that the script defines in the module later
  - A method of the kernel can make the change for the script. Its text
    goes to the interpreter with `xpin compile --select`. Such a change
    asks too:
    - `include` or `prepend` of a module that the script gives
      (`def self.helpers(m) = include(m)`), a module of the script or of
      the kernel
    - `define_method` and the like with a name that the script gives (the
      `set` of Sinatra)
    - The change counts as one of the script when an argument of the call is
      no literal and no constant, and a script called the method
      (`fx_host_given`). The value can come from the kernel all the same
      (`def self.quiet = set(:klass, 1)`, called by a script): that is an
      error too.
  - A change is an error when it replaces or hides a method that the class
    has:
    - a method from the source of the kernel: from the class, a
      superclass or a module. Private and protected methods, `initialize`
      and `attr_*` methods count. `sp_ext_names` of spinel gives the names
      (section 3.6.3).
    - a method from a builtin class (`==`, `to_s`)
  - A `def` of the top level is an error when the kernel has a top-level
    method of that name.
  - A method that the run made is not compiled: a second `set` of a new name
    is no error.
  - A new name is no error, and an `include` of a module whose methods are
    all behind the methods of the class is none. A class of the script
    under a class of the kernel can define each method. A hook that does
    nothing in CRuby (`inherited`, `method_added`) can be defined too.
  - The code of the kernel itself is no error (`fx_host_own_code`):
    - a file that spinel compiled, when a script loads it and its content
      is the same (`sp_ext_compiled_source`, and `fx_host_kernel_file` for a
      file of which `xpin compile --select` gave spinel a changed copy)
    - a text of `Fluxpinel.eval_with`, which `xpin compile --select` makes,
      where no script gives the name or the module. This one gives a
      different result with no message: when the kernel itself calls
      `helpers` or `set` and hides a compiled method, compiled code keeps
      the old method. A method that a script wrote in the module is an
      error here too.
    - a package of spinel, `lib/` of Fluxpinel, and the libraries of
      `--irb`
  - **A builtin method.** The same changes are an error on a builtin class
    or module, and on one value of such a class (`def str.upcase`). The
    message is "cannot redefine String#upcase: it is a builtin method, and
    compiled code keeps the old one. Give the method another name".
    - The methods are those of CRuby 4.0 (`fx_rs_redefines`,
      `src/responds.c`), from the table that `tools/responds_gen.rb`
      writes. Private methods count, and so does a method that a library
      adds (`Time.parse`), with the library loaded or not. It does not
      matter whether the kernel calls the method: the same script has the
      same answer under each kernel.
    - A method from a superclass or a module counts: `class String; def
      tap` hides the one of Kernel. A `def` of the top level defines a
      method of Object, so `def format` and `def to_s` are errors.
    - `method_missing`, `respond_to_missing?`, `initialize` and the like
      are errors on Object: compiled code does not call the new one.
      `Warning.warn`, `Process._fork` and `Kernel#require` are errors too.
    - A new name is no error. Neither is a method of a class of the script
      (also of one under a builtin class), of an object that `Object.new`
      makes, or of a refinement.
    - Fluxpinel with no kernel has no compiled code, and there a script
      redefines each builtin method.
  - `private`, `public` and `protected` on a method of the kernel are no
    error. The new visibility is that of a call of a script alone.
- **A class of the script under String, Array, Hash or Time.** Its object
  is a String, an Array, a Hash or a Time to the runtime, so a call in AOT
  code runs the builtin method.
  - Where the class has a method of the name (its own, one of a module, or
    an `undef`), the call is an error (`fx_hook_ext_sub`):
    `NotImplementedError`, with the message "compiled code runs
    String#upcase on an object of Title, not Title#upcase of the script:
    give the method of the script another name". A call of any other name
    runs the builtin method, as in CRuby.
  - spinel writes the check ahead of each call on a boxed receiver, when
    the program exports classes (`ext_sub_receiver`, `sp_ext_sub_recv`).
    It costs one test of a flag, which the first class of this kind sets.
  - No check is there for `to_s`, `inspect`, `==`, `===` and `<=>` (and `<`
    and its kin of a String or a Time, and `<<` of a String), nor for the
    `hash` and `eql?` of a key: a hook of the runtime runs the method of the
    script.
  - These run the builtin method, and give no error:
    - a call in a package of spinel (`set`, `json`), as CRuby has most of
      them in C
    - a method that a builtin one is made of (an `each` of the class under a
      method of Enumerable is told: `x.each_slice(2)`)
  - Where no call names the method, the runtime checks at its own place: a
    pattern (`deconstruct`, `length` and `[]`, or `deconstruct_keys`, `key?`
    and `[]`: `sp_ext_sub_pattern`), `dig`, `inject(:+)`, `[*h]` (`to_a`) and
    `f(&x)` (`to_proc`). `x.method(:size)` is checked as a call of `method`
    and of `size`.
    A String that equals a key of a Hash or another element of an Array of
    Strings (`uniq`, `&`, `|`, `-`) is checked for `eql?`, and one in
    `["b", s].max` for `<=>`, where CRuby runs them.
  - The keywords of `**h` alone are a copy of h, of the class of h, as in
    CRuby (`sp_ext_sub_kwrest`), so that a call on `**k` is checked as any
    other. An empty h is no argument, and `**k` is of its class all the same
    (`L.kwnone`). `{ **h }` and `f(c: 1, **h)` are a plain Hash, in CRuby too. A
    `**k` that only Symbol keys reach is a copy with no class, and the call
    that passes `**h` is checked as in the next but one item: `**k` that is
    kept (`@opts = k`) is an error there.
  - A String is checked where the call is, also in a parameter that only
    Strings reach: the bytes that a call reads lead back to the object
    (`sp_ext_sub_text`).
  - A parameter that only Arrays with elements of one kind reach, or only
    Hashes with keys of one kind, takes a copy of the object, which has no
    class of the script. The call from the script is checked instead
    (`emit_ext_param_check`, `fx_hook_ext_sub_pass`), by what the method can
    do with the parameter, also in the methods that it passes it to:
    - It can call a method that the class has: `NotImplementedError`,
      "Item.push takes a copy of an object of Stack, and can run Array#size
      on it, not Stack#size of the script: give the method of the script
      another name".
    - It can keep the copy or hand it on (in an Array, a Hash, a variable
      that is no local, a Proc, a Thread, a `yield`, an exception), or spinel
      cannot follow it: `NotImplementedError`, "... can keep it or hand it on
      as a plain Array, with no class Stack: give it a plain Array (to_a)".
    - The copy itself is the answer: the script gets its own object back,
      with the changes that the method made (`fx_ext_sub_back_u`). Where the
      object changed too, in a block of the script, it is a
      `NotImplementedError`. A copy that a keyword took is not given back:
      it is an error as one that the method keeps.
    - The changes of a method that answers something else, or that raises,
      stay in the copy, as with a plain Array.
    - It can ask the copy something that the object answers otherwise:
      `NotImplementedError`, "... can ask it whether it is a Comparable,
      which a plain Array answers otherwise: give it a plain Array (to_a)"
      (`ext_asks_copy`, `fx_ext_sub_asked`). `class` is always so, but where
      it is only compared with a class that AOT code names, `instance_of?`
      and that comparison are so for the builtin superclass alone. `is_a?`,
      `===` and `when` are so where the script's class has the module (or
      is under the class) and its builtin superclass does not, also with a
      module that is a parameter of the method. `respond_to?(:size)` is so
      where the answer differs, and an instance variable where the object
      has it.
    - Where the module is neither a constant nor such a parameter, each
      object of a script's class is an error, also where the answer would be
      the same (the module is `Array`): it can be the class of the object.
  - A plain Array or Hash passes as before.
  - An object that AOT code has as itself (boxed, a String, an Array or Hash
    of mixed elements) answers for its own class: `class`, `is_a?`, `===`,
    `case`, `instance_of?`, `superclass`, `dup` and `clone`, and the instance
    variables. The runtime asks Fluxpinel for them (`sp_ext_cls_name_fn`,
    `sp_ext_cls_super_fn`, `sp_ext_cls_le_fn`, `sp_ext_object_fn`). The same
    hooks answer for an object of any other class of the script. Where AOT
    code asks this of a String or an Array of mixed elements that is in no
    variable, and it is such an object, it is a `NotImplementedError`: "put
    it in a local variable first".
  - A method that only the script's class has (`Title#shout`) is a
    NoMethodError in AOT code, and `respond_to?` answers false there.
    This is so for every class of the script, one under Array, Hash, String
    or Time as well as one under Object.

### 5.2 eval

AOT code calls `Fluxpinel.eval` with a String, and Fluxpinel evaluates it at the top
level (section 3.6). The string sees the classes and the modules of the
kernel. It does not see these things of the kernel, which are C variables:

- the locals of the AOT method
- a global variable that AOT code assigns
- a constant that is not a class or a module, unless AOT code gives it
  with `Fluxpinel.constant` (section 3.6.5)

A global variable of the string is in the table of Fluxpinel (section
3.3.4). AOT code does not see it. `eval` with a binding needs the locals,
so it needs a change to spinel.

`Fluxpinel.eval_with` is the call for a String that reads locals (section
3.6.5). AOT code gives the names and the values of those locals with the
call. The String does not write a local of AOT code.

### 5.3 Dynamic dispatch

Spinel resolves a call at compile time:

- A call of a method that no class defines compiles. The call raises
  `NoMethodError` at run time.
- Spinel calls `method_missing` where the analysis knows a class of the
  receiver that defines it (`docs/limitations.md` of spinel).
- `send` with a computed name calls a method of the program. Spinel
  refuses a shape that its dispatch by name does not cover
  (`test/defer/deferred_runtime_send.rb` of spinel).
- Spinel refuses `define_method` with a name that the program makes at run
  time.

This form is not implemented. AOT code does not hand a call by name that
it cannot resolve to Fluxpinel. The hooks of the runtime (section 3.6)
are the exception: they answer operators, conversions and the text of an
object. A build of `xpin compile --select` gives a
place that spinel refuses to Fluxpinel by a rewrite of the source
(section 3.3.22).

### 5.4 A server in two settings

A server has a thread for each connection, over `TCPServer`. Its
framework and its application are one source, written in the Ruby that
spinel compiles. The source runs under Fluxpinel alone, and as the kernel
of a host build.

### 5.4.1 Development: Fluxpinel alone

`fluxpinel server.rb` runs the whole server in the walker.

- **Threads.** The walker runs one thread at a time (section 3.3.5). A
  thread that waits (in `accept`, a read, `Queue#pop`) gives its turn up.
  A thread that computes keeps its turn for 10 ms, then the next thread
  runs. `RUBY_THREAD_TIMESLICE` sets that time in milliseconds, as in
  CRuby.
- **Many connections.** A server with 5,000 open event streams answers a
  short request in 0.2 ms, and a write to each stream takes 0.3 s. The
  memory is 36 kB for a stream. These numbers are those of CRuby within
  a factor of two.
- **Requests that compute.** A short request beside k requests that
  compute waits about (k + 1) times the time of a turn: 20 ms for one,
  173 ms for sixteen. A compiled binary does not wait, as its threads run
  on more than one core.
- **A file that changes.** `Kernel#load` runs a file again, and the
  server goes on. A server loads each file whose time changed before it
  takes a request. A file with a syntax error raises SyntaxError, with
  the file, the line and the lines of the source, and the code of before
  stays. As in CRuby, a method that the file no longer has stays too.
- **Errors.** A backtrace has the file and the line of each frame. The
  top level of a loaded file is `<top (required)>`, under a frame of
  `Kernel#load`.
- **Signals.** SIGINT and SIGTERM with no trap raise Interrupt and
  SignalException in the main thread, as in CRuby. With a second thread,
  the main thread can wait where the raise does not reach it (`accept`).
  A watch then ends the process with the default of the system after one
  second (`src/walk.c`). CRuby raises there too; that needs the runtime.
  In a host build, the trap thread of the runtime takes the raise to the
  main thread, so `accept` raises. The watch ends a host whose main
  thread, or another one, is in a long C call. It waits for the end of
  a trap block that runs, until a second SIGINT or SIGTERM arrives. An
  `at_exit` block that one of the two ends gives the host the end by
  that signal, as in CRuby.
- **Tests.** minitest runs: `require "minitest/autorun"` runs the tests
  of a file at the exit. Fluxpinel has no RubyGems, so `-I` names the
  directory of a gem, except for the libraries of the build (irb, reline,
  prism, rdoc, did_you_mean), which every program has at the end of
  `$LOAD_PATH`.

### 5.4.2 Deployment: a host build

`make host KERNEL=server.rb KERNEL_MAIN=Server.start EMBED=1` gives one
binary. spinel compiles the server, and Fluxpinel is in the binary for
the code that stays Ruby at run time.

- **The entry.** `KERNEL_MAIN` names a method that takes the arguments of
  the command (`def self.start(argv)`). Fluxpinel starts after the top
  level of the kernel, unless the top level calls it first (section
  3.6.5).
- **Pages from the interpreter.** The entry calls `Fluxpinel.load` one
  time for the components of the user interface. The answer is a value
  of the walker (a module). For each request, compiled code makes the
  data of the page (a Hash and Arrays, with no conversion) and calls
  `Fluxpinel.call(module, "render", [data])`. The answer is the String of
  the page.
- **Threads.** The compiled threads run on more than one core. A call of
  Fluxpinel takes the walker lock, so one page is made at a time. A small
  page takes about 2 ms, and the binary makes about 500 of them in a
  second from any number of threads.
- **The files in the binary.** `EMBED=1` puts the libraries in the
  binary, and `EMBED_EXTRA` adds the Ruby files of the program (section
  3.3.6). The binary then reads no Ruby file from the disk. It links
  shared libraries (libffi, libcrypt, and each one that `ffi_lib`
  names), which the machine must have.
- **What does not change at run time.** A file that `Fluxpinel.load` runs
  again changes the code of the walker. Compiled code does not change.

## 6. Facts about the spinel runtime

These facts apply to spinel commit `ffac8340d`.

- `lib/` holds about 47k lines of C. `lib/spinel_rt.h` holds about 21k
  lines, mostly `static inline` functions.
- The headers declare about 785 functions that take or return `sp_RbVal`.
  264 of them are `sp_poly_*`.
- Many `sp_poly_*` names exist for codegen optimizations, for example
  `_aon_cold` and `_become_handle_enc`. They are not a public API.
- The runtime has function-pointer hooks into generated code, for example
  `sp_class_name_fn` and `sp_exc_bivar_copy_fn`.
- Spinel has no mode that forces every slot to poly.
- `libspinel_rt.a` links with no generated TU. A hand-written TU supplies
  the symbol table, the builtin class names, the user exception table and
  the init hooks (`src/fx_tu.c`).
- `spinel_rt.h` declares hooks such as `sp_class_to_s` and `sp_sym_to_s`
  as `static`. Each TU that includes the header must define them. Thus all
  Fluxpinel code that uses the runtime is one TU (a unity build).
- A boxed String is its handle: `SP_TAG_OBJ` with `cls_id`
  `SP_BUILTIN_STRBUF` (-40), frozen or not.
- The integer overflow mode is a compile-time macro
  (`SP_INT_OVERFLOW_MODE_RAISE`, `_WRAP` or `_PROMOTE`). The default of
  spinel is `raise`. A host build uses the mode of its kernel
  (section 4.3).
- Exceptions use the `setjmp` frame that spinel emits for `begin`/`rescue`
  (`sp_exc_stack`, `sp_exc_top`, `sp_last_exc_cls`). Fluxpinel code can use the
  same frame.
- A host binary of the runtime alone is about 1.4 MB of text (x86_64,
  `-O2`). Most of it is `static inline` code from `spinel_rt.h`.
  Such a host links only `libspinel_rt`, makes boxed values, calls
  `sp_poly_*` operations, rescues an exception and runs the GC.
- `bop_rows[]` has 2035 rows: 958 `BOPE_TEMPLATE`, 183 with a special
  emitter and 894 `BOPE_NONE`.
- The 958 template rows give 1204 wrappers (row times receiver variant).
  A compile and a link of each wrapper give these counts:

  | result | wrappers | cause |
  |---|---|---|
  | compile and link | 1072 | |
  | skip | 123 | a fact of the compiler (see below) |
  | compile error | 6 | the result kind of the row does not match the C type of the template |
  | link error | 3 | Thread methods are in `libspinel_rt_mt.a` only |

- The skipped rows need one of these facts of the compiler:
  - an argument of no single kind (`$e` with `arg0` 0): 46,
  - a result kind that the analysis derives (`BOPR_*`, `TY_UNKNOWN`): 36,
  - a temp that the method family takes before its arms (`$T`): 31,
  - other placeholders (`$[`, `$R`, `$F`): 10.
- The wrappers cover 734 of the 1266 builtin methods (58%). By family:
  Rational 94%, Complex 96%, IO 73%, Integer 62%, String 44%, Array 22%,
  Hash 15%.
- Some runtime helpers answer `sp_oint` where the row says Integer
  (`IO#getbyte`). The wrapper boxes by the C type with `_Generic`.
- `String#crypt` needs `-lcrypt` at link time.
- Some core methods have no row in `bop_rows[]` at all. `Float#floor`,
  `Integer#gcd` and `Array#sum` are examples. Codegen writes them, and a
  `sp_poly_*` helper answers them on a boxed value.
- `spinel_rt.h` defines 75 `sp_poly_*` helpers of the form
  `sp_RbVal f(sp_RbVal)` and 49 of the form `sp_RbVal f(sp_RbVal, sp_RbVal)`.
  Their names do not always equal the method name (`sp_poly_int_gcd` for
  `gcd`).
- The GC modes of spinel catch a missing root in the walker. With the root
  of an Array literal removed, `test/m2/gc_stress.rb` gives the correct
  output in a plain run. It gives a wrong output with `SPINEL_GC_STRESS=1`,
  and it aborts with `SPINEL_GC_STRESS=2 SPINEL_GC_VERIFY=1`.
- `make oracle` gives the coverage of Fluxpinel now. `build/oracle/report.md`
  counts each class and names the largest blockers.
- The single-threaded runtime archive lacks the parts of the scheduler
  that park a green thread: `sp_sched_sleep`, `sp_Thread_stop` and
  `sp_Mutex_sleep`. Only `libspinel_rt_mt.a` has them.
- A Thread name that is a heap String is freed by a minor collection when
  the Thread is the main one: `Thread.current.name = "main-" + x` and a
  collection, then `Thread.current.name` reads a freed slot. AOT code and
  Fluxpinel both fail under `SPINEL_GC_STRESS=2`. AOT code meets it less often,
  since a literal there is a static String (`gc_minor_thread_local_slot`
  passes AOT and fails Fluxpinel under the stress mode).
- The runtime shows a class value by its name, through
  `fx_class_name_hook`. Thus `p K` for a Struct class with
  `keyword_init: true` shows `K`, but CRuby shows `K(keyword_init: true)`.
- `sp_re_matchdata` sets the captures of a match but not the positions
  (`sp_re_caps`) that `sp_re_last_matchdata` reads. Fluxpinel sets the
  registers again from the MatchData, so `$~` after `str.match(re)` reads
  this match.
- spinel freezes each plain String literal, and the `.expected` of a test
  is the answer of CRuby with frozen literals. Fluxpinel freezes each
  literal too. One text has one String: the String of a literal is the one
  that `String#-@` answers for its text (`fx_frozen_literal`). A file with
  `# frozen_string_literal: false` keeps mutable literals, as in `ruby`.
  spinel ignores the comment and freezes the literals of the file too.
  With `--disable=frozen-string-literal`, the comment of each file
  decides, as in `ruby`.
- A literal with a `#{}` is a new mutable String at each run, as in spinel.
  Thus `"a" "#{'b'}"` is mutable, where CRuby freezes it. The String of a
  literal, and of `-s`, takes no singleton class (`class << "s"` raises
  TypeError), as in CRuby: each literal of the same text is that object.
- `rescue` lets a program reach two old defects of Fluxpinel. A generated
  wrapper whose row has no argument kinds takes any argument: `"s".include?(:x)`
  passes a Symbol to `sp_str_include`, which crashes
  (`param_include_body_widen`). A rescue with `retry` around a method that
  Fluxpinel lacks retries forever (`string_split_local_each_retry`).
- A comparator block that does not compare (`sort { |x| x.length }`) gives
  an order that depends on the sort algorithm. Fluxpinel uses a stable merge
  sort, and CRuby uses its own quicksort. `comparator_block_arity` differs
  for this reason.
