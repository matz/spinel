# Guideline: where a library lives

This document gives the rules for the place of a library that a program
loads with `require "name"`. The rules tell what a change must keep.
[design.md](../design.md), section 3.3.6, tells the order in which a
`require` looks for a file. [gems.md](gems.md) has the rules for a gem.

## Terms

- **A package** is a library in the directory `packages` of spinel. A
  compiled program and the interpreter use the same Ruby files of it.
- **An added file** is `lib/fluxpinel/NAME.rb` of Fluxpinel. The
  interpreter loads it immediately after the package `NAME`. It adds what
  the package does not give the interpreter.
- **A file in place of a package** is a file of the `lib` directory of
  Fluxpinel with the name of a file of a package (`lib/erb.rb`). The
  interpreter finds it first, and the file of the package does not load.
- **A feature of the runtime** is a library in C in the directory `src`
  of Fluxpinel, such as `socket` or `ostruct`. Its `require` loads no
  file.
- **A fetched library** is a library in Ruby that the build fetches at a
  fixed version. The file `IRB_LIBS` names each one and its version.
- **FFI** is the way to call a C function of a shared library from Ruby
  code (the package `ffi`).

## Rules

1. **A library that has a package uses the package.** The interpreter and
   a compiled program then use one implementation.
2. **When a package lacks a thing, correct the package first.** When a
   compiled program can have the thing too, make a pull request for the
   package of spinel. Do not write it in Fluxpinel alone. A feature that
   neither the package nor an added file (rule 3) gives has no support.
   Fluxpinel does not keep a copy of the library of CRuby for it. When a
   program needs such a feature, open one issue for it.
3. **An added file has only what the package cannot give the
   interpreter.** There are two kinds:
   - a thing that a compiled program cannot have, such as a method that
     needs `eval`, or code that makes a class from a name at run time
   - a thing that the compiler writes at compile time, so that the
     package has no Ruby code for it

   The comment at the top of the file tells what the package lacks, and
   which of the two kinds it is. When an added file has a thing that a
   compiled program can have too, move that thing to the package. The
   size of the file does not change this rule.
4. **Do not put a file in place of a package.** There are two exceptions:
   - The compiler writes the code of the package at compile time, and the
     file of the package is almost empty (`forwardable`).
   - The file of the package declares a C extension, which Fluxpinel does
     not load. The file of Fluxpinel does the same work with FFI
     (`sqlite3/sqlite3_native`).

   `make guideline-audit` checks this rule.
5. **Do not copy the source of a library of CRuby into the `lib`
   directory of Fluxpinel.** For a large library in Ruby, make it a
   fetched library, or leave it to a gem.
6. **A fetched library does not come before a package of the same name.**
7. **A small library that has no package is a Ruby file `lib/NAME.rb`.**
   The comment at the top of the file says that spinel has no package of
   the name. When spinel gets such a package, remove the file, or make it
   an added file.
8. **Write a library in C only when Ruby code cannot do the work.** Ruby
   code on a package or on FFI comes first. C is for a library that needs
   a function or a structure of the runtime of spinel.
9. **The README names each library that gives different results in the
   interpreter and in a binary.**

## Reasons

- The purpose of Fluxpinel is that one program gives the same result in
  the interpreter and in a binary. Two implementations of one library add
  places where the two results differ.
- A package gives one implementation to the interpreter and to the
  compiled code. A correction of the package corrects both.
- In a binary of `xpin compile --select`, the compiled part keeps the
  package, and the interpreted part gets the file in place of it. One
  class then has two definitions. [boundary.md](boundary.md) has this
  case: the interpreted part defines a method of a compiled class again.
- A copy of a library of CRuby becomes old at each change of CRuby.

## The state of the libraries

The files of this section are work to do. Remove a file when the package
has the same thing. Remove it too when the features that the package
lacks have no support (rule 2). When only a thing that the package
cannot have stays, make the file an added file (rule 3).

These files do not fit rule 4, 5 or 6:

- `lib/erb.rb` and most files of `lib/erb/` are copies of erb 6.0.7 of
  CRuby, and they load before the package `erb`. The package renders a
  template whose only Ruby code is `<%= name %>`. The interpreter has
  the other features through the copy at present. When the copy goes,
  rule 2 applies to them.
- `lib/delegate.rb` loads before the package `delegate`.
- `lib/English.rb` loads before the package `English`.
- `lib/io/nonblock.rb` loads before the file of the package `io`.
- The fetched library `did_you_mean` loads before the package
  `did_you_mean` in the interpreter.

These added files do not fit rule 3. Each has a thing that the package
has, or that the package can have:

- `lib/fluxpinel/etc.rb`
- `lib/fluxpinel/strscan.rb`
- `lib/fluxpinel/pty.rb` (the method `PTY.open`)
- `lib/fluxpinel/openssl.rb`
- `lib/fluxpinel/did_you_mean.rb`

## What a change must not do

- Do not write a correction in an added file when the package can have
  the same correction.
- Do not define a method of the package again in an added file. Only add
  methods. When no other way exists, give the reason in the comment at
  the top of the file.
- Do not add a library file that has no comment at its top.
