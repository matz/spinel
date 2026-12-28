# Guideline: C code that uses the runtime of spinel

This document gives the rules for the C code in `src` of Fluxpinel that
uses the runtime of spinel. The rules also apply to a change of the
runtime that Fluxpinel needs. [design.md](../design.md), sections 3.3.5
and 7, and [development.md](../development.md), "When a change of spinel
breaks a check", describe how the parts work.

## Terms

- **The runtime** is the C code in the directory `lib` of spinel. A
  compiled program and the interpreter use the same runtime.
- **A value of the heap** is a value in the memory that the collector
  manages: a String, an Array, a Hash or an object.
- **A root** tells the collector that the code uses a value. A
  collection can free a value of the heap that has no root.
- **The state of the interpreter** is the data that the interpreter
  keeps for the whole run: the struct `L` and the `static` variables of
  `src`.
- **The walker lock** is the one lock that guards the state of the
  interpreter. A thread holds it while it runs code of the interpreter.
- **To park** is to stop and wait for another thread or for I/O. Another
  thread can start a collection while a thread parks.
- **A hook** is a function pointer of the runtime. The runtime calls it
  to ask for the behavior of a class.

## Rules

1. **A value of the heap that a C variable holds across a call that
   allocates, parks or runs Ruby code has a root.** Usually the macro is
   `SP_GC_ROOT_STR`, `SP_GC_ROOT_RBVAL` or `SP_GC_ROOT`, by the type of
   the value. Most functions of the runtime allocate. When you are not
   sure, add the root.
2. **A store of a pointer into an object of the heap uses a setter of
   the runtime, or `sp_gc_wb` comes first.** Without this write barrier,
   a minor collection frees a young object that an old object holds.
3. **A call that can park gives up the walker lock.** Use `FX_UNLOCKED`.
   When the result is a value of the heap, use `FX_UNLOCKED_ROOT`.
   `make park-audit` checks these calls.
4. **Code that enters the interpreter takes the walker lock.** A hook
   that runs code of the interpreter uses `FX_HOOKED`. A handler of an
   exception uses `FX_TRY_PUSH` and `FX_TRY_LANDED`, which takes the lock
   back.
5. **The collector marks each value of the heap that the state of the
   interpreter holds.** When a new `static` variable or a new field of
   `L` holds a value of the heap, mark it in `fx_hook_mark`
   (`src/object.c`).
6. **After a change of the C code, run the tests in the stress mode of
   the collector.** `SPINEL_GC_STRESS=2 SPINEL_GC_VERIFY=1` finds a
   missing root that a plain run does not show. `make test` and
   `make test-host` include a run in this mode.
7. **Do not add code that writes a value of the runtime as a literal
   number.** Use the name that the runtime gives (`SP_BUILTIN_*`,
   `SP_TAG_*`, `SP_STR_MARKER_*`). Use a function of the runtime when one
   fits. When no function fits and other code needs the same read, send a
   pull request that adds one to the runtime.
8. **A new hook that a compiled program can set too keeps the earlier
   function.** When there is one, the hook calls it for a value that
   Fluxpinel does not answer. Without the call, the behavior of a
   compiled class changes. A change of the behavior of a hook is a
   change of the boundary ([boundary.md](boundary.md)).
   `make guideline-audit` finds a hook that does not save the earlier
   function.
9. **A change of `lib` for Fluxpinel does not change the behavior of a
   program that has no interpreter, and that program does not become
   slow.** The correction of a defect is the exception (rule 10). Say in
   the pull request how you checked it. The change follows the
   `CONTRIBUTING.md` of spinel.
10. **A defect of the runtime follows principle 7 of
    [principles.md](principles.md).** Add the program that shows the
    defect as a test of spinel.

## Reasons

- A plain run seldom shows a missing root or a missing write barrier.
  The value breaks only when a collection runs at that moment. The
  broken value then shows as another defect in a different place.
- A thread that parks with the walker lock stops each other thread that
  needs the interpreter. The program then stops.
- The API of the runtime is internal and changes often. A literal number
  gives no error when spinel changes the meaning of the value. A name of
  the runtime follows the change.
- A compiled program and the interpreter share the runtime. A way around
  a defect in Fluxpinel leaves the defect in the compiled program.

## What a change must not do

- Do not omit a root because the value is "probably" safe.
- Do not add an entry to the table `ALLOW` of `tools/park_audit.rb` for
  a call that can park. An entry is for a call whose receiver cannot
  park, and the entry gives the reason.
- Do not use only a plain run as the check of a change of the C code.
- Do not keep a copy of a `static` state of the runtime in Fluxpinel.

## Not decided

- A run of all of `make test-xpin` (compiled binaries) in the stress
  mode of the collector. Some of its binaries run in that mode.
- A test with 2 or more workers for a change that has an effect on
  threads.
- The functions of the runtime that are a stable API for Fluxpinel. At
  present, each function is internal.

A contributor does not decide these items in a pull request. Open an
issue and ask.
