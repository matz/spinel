# Guideline: the boundary between compiled code and the interpreter

This document gives the rules for a change of how compiled code and the
interpreter see each other in one binary. The rules tell what a change
must keep. A rule can name a part that Fluxpinel does not have.
[design.md](../design.md), sections 3.6 and 5.1, tells how the boundary
works.

## Terms

- **The compiled part** is the program that spinel made into C.
  `design.md` and the source call it the **kernel**.
- **The interpreted part** is the Ruby code that the interpreter runs: a
  loaded file, the String of an `eval`, a line of IRB. `design.md` and
  the source call it a **script**.
- **The boundary** is each place where one part uses a thing of the other
  part: a class, a method, an object, a constant or an instance variable.
- **The table** is the list of the public methods of the compiled
  classes. spinel writes it (`--ext-class`). The interpreter calls a
  compiled method through the table, or through an entry (`--ext-entry`).
- **A field** is the member of the C struct of a compiled class that
  holds one instance variable. The compiler gives a field to each
  instance variable that the compiled part names.
- **A hook** is a function that the runtime asks for the behavior of a
  class: its comparison, its text, its name. A binary has one of each
  hook, and the two parts share it.

## Rules

1. **The direction.** The interpreted part sees the classes, the public
   methods and the objects of the compiled part. The compiled part
   reaches the interpreted part only in these ways:
   - the fixed entries (`Fluxpinel.call`, `Fluxpinel.eval_with` and the
     others of `design.md`, section 3.6.5)
   - the hooks
   - a block or a Proc that the interpreted part passes
   - an exception or a `throw`

   Do not add a way in a pull request. Open an issue and ask first.
2. **No different result without a message.** When an operation uses a
   thing that it cannot see across the boundary, raise an error, or print
   one line at build time. Do not add a place that answers an old value
   or an empty value with no error. `design.md` names the places of this
   kind that exist.
3. **One operation gives one result from both parts.** Do not add a state
   in which only one part uses a definition of a method. Do not add a
   state in which only some forms of a call use it.
4. **`design.md` lists the places that fail to see with no message.** A
   change that corrects one of them removes it from the list. A change
   that finds a new one adds it to the list.
5. **A list of names tells its source.** A change can close a gap with a
   list of class names or method names in the source. A comment then
   tells which table or file of spinel gives the list. When no source
   gives it, the comment says that the list is not complete.
6. **A commit that changes the boundary corrects `design.md`, section
   3.6, in the same commit.**
7. **A test of the boundary calls from both parts.** Compare the result
   of a call from the interpreted part with the answer of CRuby. Do the
   same for a call from the compiled part.

## Reasons

- A user writes one Ruby program. The user does not know for each line
  which part runs it. When one `sort` uses different definitions at
  different places, the user cannot find the cause.
- An error shows the user where the boundary is. A different result with
  no message does not.
- The compiled part is fast because the compiler selects the target of a
  call at compile time. A compiled part that always looks at the
  interpreted part loses that speed. Thus the direction is one way.

## An example of the state of the boundary

A compiled class `Item` has the methods `<=>`, `==` and `n`. Suppose that
the interpreted part could define the three methods again. After that, the
code of the compiled part would do this:

- A call of `sort`, `include?` or `max` uses the new `<=>` and the new
  `==`. The comparison goes through a shared hook.
- A direct `a <=> b` or `a == b` uses the new definition when the
  compiler does not know the class of `a`. When the compiler knows it,
  the call uses the old definition, with no error.
- A call of `n` uses the old `n`, with no error.

In CRuby, each call uses the new definition. This difference does not fit
rule 3, so the definition is an error. The same is true of a method of a
builtin class (section 5.1 of `design.md`). It is also true when a method
of the compiled part makes the definition for the interpreted part, with a
name or a module that the interpreted part gives (`set :name, value`,
`helpers Format`).

## What a change must not do

- Do not change a hook with a test that calls only from the interpreted
  part. A call from the compiled part goes through the hook too.
- Do not add a behavior that differs from `design.md` without a
  correction of `design.md`.

## Not decided

- Whether the compiled part sees an instance variable that the
  interpreted part added and that has no field.

Do not decide one of these items in a pull request. Open an issue and ask.
