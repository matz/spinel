# Guideline: the concept of Fluxpinel

This document tells what Fluxpinel is for. The other guidelines are rules
that keep this concept. When you are not sure that a change fits the
concept, read this document again.

## Terms

- **spinel** is the compiler. It compiles a Ruby program ahead of time
  to native code.
- **The interpreter** is the part of Fluxpinel that runs a Ruby program
  from its source.
- **A binary** is the file that `xpin compile` makes.
- **The log of the build** is the lines that `xpin compile --select`
  prints. A line names a place of the program that the interpreter runs.

[principles.md](principles.md) has more terms.

## The concept

1. **A program that does not need speed runs, whatever it does.** The
   interpreter runs it.
2. **A program that needs a speed near the speed of spinel cannot do
   everything.** Fluxpinel does not try to give everything at that
   speed.

Slow or fast, a program gives the same result.

## The two ways

Two ways lead to a binary in which native code and the interpreter work
together. Fluxpinel supports both ways.

- Compiled code gets a dynamic layer. The author writes the heavy part
  in the form that spinel compiles. At run time, the program loads a
  script, a plugin or a console. `examples/logq` is such a program.
- A program that runs in the interpreter gets a native part. "The goal"
  and the wall of "What a contributor can do" describe this way.

## The goal

- Almost any application runs.
- When the author writes an application with no thought of speed, the
  interpreter runs many places of it. Such an application is probably
  slow.
- The log of the build tells which places the interpreter runs.
- The author uses the log, and writes those places again in a form that
  spinel compiles. The log thus leads the author to a fast form.

## The balance

The aim is that one place that spinel refuses does not make all of the
program slow.

- The interpreter and the native code share one runtime. Each calls the
  other in the ways that [boundary.md](boundary.md) gives. The
  interpreter runs the refused place, and the native code runs the rest.
  Such a program can have a practical speed.
- Some refusals send all of the program to the interpreter. Accept that
  only when it is technically not possible to avoid it.
- A design that avoids it keeps the result correct. It does not make
  compiled code slow for a program that has no such place.
- The goal is this practical balance: a binary in which native code and
  the interpreter work together. It is not a program that is all native
  or all interpreted.
- Fluxpinel leads the author to a larger native part.

## The present state

Fluxpinel is on the way to the goal.

- Some programs do not run.
- The advice for speed is not complete.
- For some programs, one refused place sends all of the program to the
  interpreter, also where a design can avoid it. The log then gives one
  reason only.

## What a contributor can do

- A contributor who understands the concept can write a change that
  makes more programs run. Such a change is fine at present.
- Fluxpinel must go over a wall later. The wall is the step from a
  program that runs in the interpreter only to one binary: spinel
  compiles a part of the program, and the interpreter runs the rest.
- A change with a design that can go over the wall is the preferred
  change.
- A change with a design that clearly cannot go over the wall is not
  the preferred change.

## A design that can go over the wall

Answer these questions before a change that makes more programs run:

- Build the program that the change makes run with
  `xpin compile --select`. Does spinel compile a part of it, with the
  same result?
- When the compiled part has the thing that the change adds, is it the
  same thing? Such a thing is a class, a method, a library or a way to
  find a file.

One "no" does not refuse a change. The pull request then tells how the
design can change later, so that the answer becomes "yes". When the
design clearly cannot change so, the change is not the preferred one.

## Reasons

- The same code cannot be fast and do everything. spinel is fast because
  it knows the form of the program at compile time. Thus the interpreter
  makes each program run, and spinel makes a program fast.
- The log of the build leads the author to a fast form. When the
  interpreter runs all of a program, the log gives one reason only. It
  does not show the author the other places.
- A thing that the compiled part can have too, and that only the
  interpreter has, makes the wall higher. So does a thing that the two
  parts have as two different things.

## The other guidelines

- [principles.md](principles.md): the principles and the procedure for
  each change.
- [boundary.md](boundary.md) and [select.md](select.md): the rules of the
  boundary between the compiled part and the interpreter.
- [gems.md](gems.md), [libraries.md](libraries.md) and
  [builtins.md](builtins.md): the rules that keep what the interpreter
  runs the same as what the compiled part has.
- [runtime.md](runtime.md): the rules of the runtime that the two parts
  share.
