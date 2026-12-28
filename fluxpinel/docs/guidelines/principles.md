# Guideline: the principles and the procedure for each change

This document gives the principles and the procedure that each change of
Fluxpinel keeps. [concept.md](concept.md) tells what Fluxpinel is for.
The other files of this directory have the rules of one subject each.
When a file of a subject and this file disagree, follow the file of the
subject, and open an issue about the difference.

Fluxpinel has places that do not fit a principle.
[design.md](../design.md) and the files of the subjects name them. A
principle tells what a change must keep. It does not say that no such
place exists.

## Terms

- **The interpreter** is the command that reads a Ruby file and runs it
  (`fluxpinel prog.rb`).
- **A binary** is the file that `xpin compile` makes. It has the code
  that spinel compiled. When the program needs the interpreter, the
  binary has the interpreter too.
- **A user** is a person who writes an application that Fluxpinel runs.
- **A contributor** is a person who changes Fluxpinel.
- **A dynamic feature** is a feature that spinel does not compile, such
  as `eval`, or a `load` of a file at run time.
- **A declaration** is a thing that the user writes for the build and
  that CRuby does not read: an inline RBS comment, or an option of `xpin`
  such as `--ext-class`.
- **A form** is one way to write a call or a statement in a program.

## Principles

1. **One program gives the same result in the interpreter and in a
   binary.** The concept of Fluxpinel needs this
   ([concept.md](concept.md)). Do not add a behavior that only one of the
   two has when both can have it.
2. **The goal is the result of CRuby.** When a change differs from CRuby
   on purpose, name the difference in one line of the
   [README](../../README.md).
3. **No different result without a message.** When Fluxpinel cannot do a
   thing, raise an error, or print one line at build time. Do not add a
   place that answers an old value, an empty value or nil with no error.
4. **Of two designs, select the safe one.** The safe design does not
   change the result of a program that works. It also shows a mistake
   early.
5. **A declaration of the user is for speed.** A program gives the
   correct result with no declaration. A declaration does not change the
   result. Do not make a design that gives a wrong result when a
   declaration is absent or present.
6. **Compiled code does not become slow for a feature that the program
   does not use.** A program that uses no dynamic feature does not pay
   for one.
7. **Correct a defect where its cause is.** Correct a defect of spinel in
   spinel, with a pull request or an issue there. Do not write a way
   around it in Fluxpinel. When no other way exists, name the issue of
   spinel in a comment.

## Procedure

1. **Before a change, read the file of its subject.** When no file has
   the subject, follow this file.
2. **A change of a behavior comes with a test.** The test compares the
   result with the answer of CRuby. When the change has an effect on a
   binary, add a test that compiles a program: `make test-xpin` runs the
   projects of `test/xpin` as binaries.
3. **A commit that changes a behavior corrects the documents in the same
   commit.** A document describes the present state. The documents are
   the README, `design.md` and the comments in the source. The comment at
   the top of a file is one of them.
4. **A change that makes a working form fail lists the forms in the pull
   request.** Before a change makes a form an error, find the forms that
   give the correct result at present.
5. **A list of names in the source tells its source.** A comment tells
   which table or file gives the list. When no source gives it, the
   comment says that the list is not complete.
6. **A new source file has a comment at its top.** The comment tells what
   the file does, and why Fluxpinel has it.
7. **Do not decide an item that a file of a subject lists under "Not
   decided".** Open an issue and ask.
8. **When a behavior does not agree with a document of the design,
   correct the one that is wrong.** When it is not clear which of the two
   is wrong, open an issue.

## Reasons

- A user writes one Ruby program. The user does not know for each line
  which part runs it. When the result differs by the place, the user
  cannot find the cause.
- An error shows the user where a limit is. A different result with no
  message does not.
- Fluxpinel has many contributors. When a document and the code
  disagree, the next contributor follows an old document, or old code
  that does not fit the rules.
- An item that a pull request decides gets the form of the first change
  that is merged. The design then has no decision behind it.

## The files of the subjects

[CONTRIBUTING.md](../../CONTRIBUTING.md) lists the files of the subjects.
