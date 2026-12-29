# Contributing

Fluxpinel takes pull requests. This document gives the rules for a change
of the directory `fluxpinel`. The rules of the repository are in the
[CONTRIBUTING.md](../CONTRIBUTING.md) of spinel. For the build, see the
[README](README.md). For the work flow and the checks,
see [docs/development.md](docs/development.md). For the design, see
[docs/design.md](docs/design.md).

The directory [docs/guidelines](docs/guidelines) has the rules of the
design. Read these two files first:

- [concept.md](docs/guidelines/concept.md): what Fluxpinel is for.
- [principles.md](docs/guidelines/principles.md): the principles and the
  procedure for each change.

Each other file has the rules of one subject. Before a change, read the
file of its subject:

- [boundary.md](docs/guidelines/boundary.md): the boundary between
  compiled code and the interpreter.
- [builtins.md](docs/guidelines/builtins.md): the builtin methods of the
  interpreter.
- [gems.md](docs/guidelines/gems.md): how Fluxpinel finds gems.
- [libraries.md](docs/guidelines/libraries.md): where a library lives.
- [runtime.md](docs/guidelines/runtime.md): C code that uses the runtime
  of spinel.
- [select.md](docs/guidelines/select.md): the rules of
  `xpin compile --select`.

## Before a pull request

Run these checks on your change, in the directory `fluxpinel`:

```sh
make test
make test-host
make regress
```

## When the Fluxpinel job is red

A change of spinel can break a check of Fluxpinel. You do not need to know
the interpreter to correct most of these failures. Do these steps:

1. Open the failed run of the workflow `Fluxpinel`. Read the name of each
   failed step: `Build Fluxpinel`, `make test`, `make regress` or
   `make test-host`.
2. Build spinel on your machine. Run `make` in the directory of spinel.
3. Build Fluxpinel. Run `make gems`, `make libs` and `make` in the
   directory `fluxpinel`. The first two fetch what the tests read, and
   one run of them is enough.
4. Run the failed check in the directory `fluxpinel`. `make park-audit`
   and `make regress` are the fast ones.
5. Find the message of the check in the table of
   [docs/development.md](docs/development.md), section "When a change of
   spinel breaks a check". The table gives the cause and what to do.
6. Run `make test`, `make regress` and `make test-host` again.

Most failures have one of these causes:

- **The build stops.** A function of the runtime has a new name or new
  parameters. Change the calls in `src/`.
- **`park_audit` names a call.** A function of the runtime now waits. Put
  the call inside `FX_UNLOCKED`. For a call whose result is a value of the
  heap, use `FX_UNLOCKED_ROOT` (`docs/development.md` gives the forms).
- **`make regress` names a test.** A test of spinel asks for a behavior
  that the interpreter does not have. Fix the interpreter, or run
  `make agree` to take the test off the list.
- **`census` names a new shadow.** The builtin table of spinel has a new
  row for a method that the interpreter writes by hand. Add a line to
  `tools/shadowed_known.txt`.

A failure can have no line in the table: a test of `test/m3` that differs
from CRuby is one. No list takes such a test off. When you cannot fix it,
open an issue of [matz/spinel](https://github.com/matz/spinel) with the
name of the test, the output of the check and the commit of spinel. The
maintainers of spinel fix it, and the maintainers of Fluxpinel help.

A fix of the interpreter is the better result. When the fix is not small,
take the test off the list and go on. Name each test that left the list in
the commit message, with the reason. The maintainers of Fluxpinel read
these messages and correct the interpreter later.

## Tests

A change of what a Ruby program gets comes with a test.

- A test is a Ruby program in `test/m3`. `make test` runs it under CRuby
  4.0 and under Fluxpinel, and compares stdout and the exit status. A test
  has no file of expected output.
- A test of the host build goes in `test/host`. It can call the kernel of
  `test/kernel/app.rb`.
- Add the cases to the file of the same topic when one exists.
- Write a test that gives the same output on Linux and on macOS.
- When Fluxpinel differs from CRuby on purpose, say so in the pull
  request, and name the difference in the [README](README.md).

## Scope

- Keep one topic in one pull request. A small pull request is fast to
  review and seldom conflicts with another one.
- Do not edit `tools/oracle_agree.txt` or `tools/reject_agree.txt` by
  hand. `make agree` writes the lists (`docs/development.md`).
- Report a defect of spinel as an issue of
  [matz/spinel](https://github.com/matz/spinel), or correct it with a
  pull request.
- A builtin method comes from the runtime of spinel when spinel has it. A
  method that Fluxpinel writes by hand needs a reason (`docs/design.md`,
  section 3.2.2). `make regress` fails when such a method answers a call
  that a generated wrapper fits.

## Style

- Follow the code around your change.
- Write comments, commit messages and documents in English, in ASCII.
- A comment tells why the code is as it is. It does not tell the history
  of the code.
- Leave no whitespace at the end of a line.
- A document describes the present state. The history of a change goes in
  the commit message.
- Write documents in short sentences, in the active voice and in the
  present tense.

## Commit messages

- The subject is a sentence that states what Fluxpinel does after the
  change: "File.identical? takes an open File by fstat of its descriptor".
- The body states what was wrong and how the change corrects it.
