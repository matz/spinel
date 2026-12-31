# Guideline: the builtin methods

This document gives the rules for a change of the builtin methods of the
interpreter. [design.md](../design.md), section 3.2, describes how the
interpreter finds a builtin method. Section 3.2.2 describes the checks.

## Terms

- **A builtin method** is a method of a class that Ruby has from the
  start, such as String, Array or Hash.
- **The table of spinel** is `bop_rows[]` in `src/builtin_ops.c` of
  spinel. A row gives the C code for one method name.
- **A generated wrapper** is a C function that the build of Fluxpinel
  makes from a row of the table. It calls the function of the runtime
  that the compiled code calls.
- **A hand-written method** is a builtin method that Fluxpinel writes
  itself, in C or in Ruby (`src/prelude.rb`).
- **A shadow** is a hand-written method that answers a call while a
  generated wrapper fits the call.

## Rules

1. **A builtin method uses a generated wrapper.** The interpreter and
   the compiled code then call the same function of the runtime.
2. **A hand-written method has a reason that spinel cannot remove.**
   There are three kinds:
   - The method calls a block of the interpreter.
   - spinel has no row and no function of the runtime for the method.
   - spinel has a row, and the row lacks a thing that a compiled program
     gives. The method has a line with the reason in
     `tools/shadowed_known.txt`.
3. **A new hand-written method names its reason in a comment.** The
   comment tells which of the three kinds it is.
4. **A hand-written method of the second kind is a candidate for a pull
   request to spinel.** [work_items.md](../work_items.md), section 5,
   tells when such a change starts.
5. **A hand-written method follows the C code that spinel writes for the
   same call.** The comment of a new method names the row or the
   function that the method follows. When the result of a compiled
   program differs from the result of CRuby, the method gives the result
   of the compiled program. The result of a row alone is not that
   result. Report the difference to spinel
   ([principles.md](principles.md), principle 7), and name it in the
   README (principle 2).
6. **When a row of spinel covers a hand-written method completely,
   remove the method.** `make regress` and `make census` find a shadow.
7. **Do not add a line with no reason to `tools/shadowed_known.txt`.**
   The reason tells what the row of spinel lacks for the interpreter.
   Use it as the text of an issue of spinel. The issue does not wait for
   a target. When the row of spinel has the thing, remove the line and
   the method.
8. **A wrapper that the build turns off has a line with a reason in
   `tools/bop_off_known.txt`.**

## Reasons

- A hand-written method is a second implementation. When spinel changes
  the C code of the same method, the hand-written method does not
  follow. The tests of spinel show such a difference only where a test
  covers the method.
- [concept.md](concept.md) names the cost: a thing that the two parts
  have as two different things makes the wall higher.
- The interpreter keeps what spinel does not do at run time: the walk of
  the program, `eval`, `binding` and the method tables. The hand-written
  methods are in place of a thing that spinel does not give yet. Their
  count goes down when spinel gives more.
- In one binary, the compiled part gives the result of spinel. A
  hand-written method that gives the result of CRuby there makes the two
  parts differ ([principles.md](principles.md), principle 1).

## What a change must not do

- Do not write a method by hand to get the result of CRuby when the
  generated wrapper gives the result of a compiled program. Correct
  spinel.
- Do not add a line with no reason to `tools/shadowed_known.txt` or to
  `tools/bop_off_known.txt` to make a check pass.
