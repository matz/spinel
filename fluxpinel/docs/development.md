# Development

This document gives the work flow of Fluxpinel development. For the build
of Fluxpinel alone, see the README. For the design, see
[design.md](design.md).

## The spinel checkout

Fluxpinel is the directory `fluxpinel` of the repository of spinel. It
builds against the spinel of that checkout. Run the commands of this
document in the directory `fluxpinel`.

- `make deps` builds the spinel of the checkout in place.
- `make` stops when the spinel of the checkout is not built.
- A change of a file of spinel makes the build of Fluxpinel read spinel
  again. The change does not need a commit.
- To build on another spinel checkout, set `SPINEL` in `config.mk`. Git
  does not track `config.mk`.

```make
SPINEL = $(HOME)/work/spinel
```

The build of spinel and `make gate` of spinel do not read the directory
`fluxpinel`.

`--irb-port` needs a Reline that runs on a socket. Set `GEM_DIRS_FIRST` in
`config.mk` to the lib directory of that Reline. Without it, `make test`
skips the case of `--irb-port` and its last line counts the skip.

```make
GEM_DIRS_FIRST = $(HOME)/work/ruby/reline/lib
```

The runtime API of spinel is internal and changes often. See "When a
change of spinel breaks a check" below.

## The libraries of IRB

`--irb` runs irb, reline, prism, rdoc and did_you_mean under Fluxpinel.
The build has a copy of each in `deps/libs`, at a fixed version. The
design document has the details (section 4.2).

- `IRB_LIBS` names the version and the SHA-256 of irb, reline, rdoc and
  did_you_mean.
- The Ruby library of prism comes from the spinel checkout.
- The `Gemfile` names the gem of prism at the same version
  (`PRISM_VERSION` of the Makefile of spinel). `test/irb.rb` runs the
  IRB of CRuby with that gem, as IRB indents a line by what prism
  answers. After a change of spinel that changes the version, the test
  stops and names the version: change the `Gemfile` and run `make gems`.
- `make libs` fills `deps/libs`. `make deps` runs it.

Run `make libs` after a change of `IRB_LIBS`. To move a library to a new
version, write the version and the SHA-256 of its `.gem` file in
`IRB_LIBS`. Then run `make libs`, `make` and `make test`.

When a library is missing, each `make` prints a warning that names it.
The build goes on, and `--irb` of that build does not start.

## The gems of the tests

`test/m3/ffi_gem.rb` compares with the ffi gem under CRuby. The `Gemfile`
names the gem. Run `make gems` once, and again after a change of the
Ruby. It runs `bundle install`.

Fluxpinel does not run under Bundler. Make and the tests call `ruby` with
no `bundle exec`. Git does not track `Gemfile.lock`.

## The checks

| Command | What it does | Time |
|---|---|---|
| `make test` | runs `test/m2` and `test/m3` under CRuby and Fluxpinel, and `test/console` through the console of both, plain and under GC stress, then the cases of the command line in `test/cli/cases.rb`, `spinel run` and `spinel irb` (`test/spinel_run.rb`) and the sessions of IRB in `test/irb`, and IRB on a pseudo terminal (`test/irb_tty.rb`) | about 2 minutes |
| `make test-host` | builds the host with `test/kernel/app.rb`, then runs the same tests and `test/host` on it; then builds a host with `test/kernel/bare.rb`, a kernel with no entry, and runs `test/host_bare` | about 2 minutes from a clean build |
| `make test-xpin` | runs the subcommands of `xpin` on the projects of `test/xpin` with no `ruby` on `PATH`, compares the output of each binary with CRuby, builds with a package that has C code, and checks the failures (`test/xpin.rb`) | about 75 seconds |
| `make test-install` | installs into `build/install/prefix`, runs the four commands there (`test/install.rb`), and runs `test/xpin.rb` with the build kit of the install | about 75 seconds after a first run, which also builds the install |
| `make test-bootstrap` | builds in two stages with no `ruby` on `PATH` (`BOOTSTRAP=1`), compares the generated files with the ones of the plain build, and runs the cases of the command line | about 90 seconds from a clean build |
| `make test-dist` | makes the source archive, installs from it with no `ruby`, `git` or `curl` on `PATH`, and runs `test/install.rb` and `test/xpin.rb` on the result | about 3 minutes |
| `make test-rbenv` | makes the source archive and the definition for ruby-build, installs through ruby-build, and runs `test/install.rb` and `test/xpin.rb` on the result; a machine with no ruby-build skips it | about 3 minutes |
| `make regress` | runs the spinel tests in `tools/oracle_agree.txt` under Fluxpinel | about 10 seconds |
| `make test-valgrind` | runs one session of IRB (`VALGRIND_SESSION`) under valgrind and fails on a read or a write outside a block | about 30 seconds |
| `make agree` | runs all the spinel tests under Fluxpinel, writes `tools/oracle_agree.txt` again and runs `make regress` | about 2 minutes |
| `make oracle` | runs all the spinel tests under CRuby, Fluxpinel and AOT | about 40 minutes |
| `make optcarrot` | runs optcarrot under CRuby and Fluxpinel and compares the checksums | about 25 seconds for 180 frames |

Run `make test` and `make regress` after each change. Run `make agree`
after a change that makes more spinel tests pass. Run `make oracle` to
find a defect of spinel.

`make regress`, `make agree` and `make oracle` need Fluxpinel in the
promote mode, which is the default (`INT_OVERFLOW`). They stop on a build
of another mode.

`test/xpin.rb` runs its sections in threads, one for each project, as a
build uses one processor.

### make regress

`tools/oracle_agree.txt` names the spinel tests that Fluxpinel answers
right. `make regress` runs each of them under Fluxpinel and compares stdout
with the `.expected` file of the test. It does not compile the tests with
spinel, so it is fast.

- A test that no longer gives the CRuby answer makes the run fail. The run
  prints the name and the first line that differs.
- For each failed test, the run tells if the test changed in spinel since
  the list was written. The first line of the list names that commit of
  spinel. A test that did not change points to the runtime of spinel or
  to Fluxpinel. A checkout of spinel with no history gives no such line.
- The outputs of a failed test go to `build/regress/cases/<test>/`.
- For a test that fails on a missing method, the run prints the state of
  the method (see `make why` below).
- A listed test that is no longer in the spinel corpus gives a warning
  only.
- The run collects the shadows: a call that a hand-written method answered
  while a generated wrapper fits it (`FX_TRACE_SHADOW=1`, see
  `docs/design.md`, section 3.2.2). `tools/builtin_census.rb` then prints
  the counts of the builtin layer and fails on a shadow that
  `tools/shadowed_known.txt` does not list. A listed shadow with a reason
  stays until spinel gives what the reason names; one with no reason is a
  method to remove. `make census` prints the counts of the last run.
- The census also reads `build/bop_off.tsv`: the generated wrappers that
  do not compile or link, which the build turns off. It fails on a wrapper
  that `tools/bop_off_known.txt` does not list, and prints the error of the
  compiler. Make `tools/bop_gen.c` fit the row. To go on with the wrapper
  off, add a line with the reason to `tools/bop_off_known.txt`.

### make why

`make why M=name` tells why Fluxpinel has, or does not have, a builtin
method. `M` is the name of the method (`b`), or the method as an error
names it (`String#b/0`).

```
$ make why M=numerator
numerator: 5 rows in the builtin table of spinel
  complex/complex              wrapper ok
  rational/rational            wrapper ok
  float/float                  wrapper off: it does not compile (...)
  int/-                        no wrapper: the row only types the call, ...
  hand-written in src/: builtin.c (1)
```

Each line is one row of the builtin table of spinel: the family and the
variant of the receiver, then the state of the generated wrapper.

| State | Meaning |
|---|---|
| `wrapper ok` | The generated wrapper answers the call. |
| `wrapper off` | The wrapper does not compile or link. The line gives the error. |
| `no wrapper` | The generator cannot expand the row, or the row has no template. The line gives the reason. |

The last line names the files of `src/` that answer the method by hand.
With no row and no hand-written method, Fluxpinel does not have the
method.

### make agree

`make agree` writes `tools/oracle_agree.txt` again. It runs each spinel
test under Fluxpinel and compares stdout with the `.expected` file of the
test. A test that gives the CRuby answer goes on the list. Spinel compiles
nothing in this run.

- The run prints the count of the tests that the list gained and lost.
- The run prints the name of each test that the list lost.
- `make agree` runs `make regress` last, on the new list. The census then
  reads the tests that the list gained.

Commit `tools/oracle_agree.txt` together with the change that moves its
contents.

### make oracle

`make oracle` writes `build/oracle/report.md`. The report gives the count
of each class and the reasons of the gaps. See design.md, section 4.

The oracle does not write `tools/oracle_agree.txt`. Its report shows the
tests in which the compiled program and Fluxpinel differ.

`tools/oracle_known.tsv` lists the known differences that the oracle
finds. The file itself tells when a line can go. The oracle fails on a
test of these classes that the list does not name:

- `aot_differs`
- `fx_only`
- `shared_differs`
- `all_differ`

For such a test, find the cause first. Report a defect of spinel to
spinel, and add a line with the reason and the report.

A compile by spinel that runs out of time gives the class `aot_timeout`.
The oracle does not fail on it.

`tools/oracle_unstable.tsv` lists the tests whose answer under Fluxpinel is
not stable. The oracle does not run a listed test. Give the reason on the
line of the test.

The spinel tests can leave scratch files in the spinel tree when Fluxpinel
stops them early. The oracle removes the files that a run adds.

### make optcarrot

`make optcarrot` fetches [optcarrot](https://github.com/mame/optcarrot) at
the commit in `OPTCARROT_COMMIT` into `deps/optcarrot`. The commit is on
the branch that spinel tests. `tools/optcarrot.rb` then runs
`bin/optcarrot -b` under CRuby and under Fluxpinel.

- The checksum of Fluxpinel must be the checksum of CRuby, or the run
  fails.
- The run prints the fps of each side.
- Pass `OPTCARROT_FRAMES=10` for a short run. A run of 10 frames prints
  no fps.

## The CI job

The workflow `.github/workflows/fluxpinel.yml` of spinel runs the checks
of Fluxpinel. It runs at these times:

- On a push to the master of spinel. A run in progress goes to its end.
  When more than one push arrives in that time, only the newest of them
  gets a run.
- On a pull request to master that changes a file of the directory
  `fluxpinel` or the workflow file.
- When a person starts it by hand.

The job does these steps:

- It builds spinel and then Fluxpinel on `ubuntu-latest`.
- It runs `make test`, `make regress` and `make test-host`. Each check
  runs when the build passes, so one run shows every check that a change
  breaks.

A failure fails the run, on a push to master too. When a change of spinel
breaks Fluxpinel, the maintainers of spinel fix it (see the
CONTRIBUTING.md of the repository). The job does not run on a pull
request that changes none of these files.

A push or a pull request that changes the directory `fluxpinel` alone
does not start the workflow `ci.yml` of spinel.

When the job fails on master, find the cause in the section "When a
change of spinel breaks a check".

## When a change of spinel breaks a check

Fluxpinel calls the functions of the runtime of spinel, reads its builtin
table and runs its tests. A change of spinel breaks Fluxpinel in one of
the ways below. Find the line by the symptom.

After a change of spinel, build spinel first (`make` in the directory of
spinel). Then run `make`, `make test`, `make test-host` and `make regress`
in the directory `fluxpinel`.

| Symptom | Cause | What to do |
|---|---|---|
| `make` stops with an error of the C compiler in a file of `src/` | Spinel removed or renamed a function of the runtime, or changed its parameters. | Change the calls in `src/`. `grep -rn sp_name src/` finds each call. |
| `make` stops with an error in `tools/bop_gen.c` | Spinel changed the types of the builtin table (a kind of type, a flag of a row). | Make `tools/bop_gen.c` fit the table. |
| `make census` prints `new wrapper off` | A generated wrapper does not compile or link. Its method is undefined now. | The line gives the error. Make `tools/bop_gen.c` fit the row, or add a line with the reason to `tools/bop_off_known.txt`. |
| A test fails with `NoMethodError` on a builtin method | The wrapper of the method is off, or the generator cannot expand its row. | Run `make why M=name`. The output gives the state of each row. |
| `make census` prints `new shadow` | A row of spinel now answers a method that Fluxpinel writes by hand. | Remove the hand-written method, or add a line with a reason to `tools/shadowed_known.txt`. |
| `make regress` prints `the test changed in spinel` under a test | The test asks for a behavior that Fluxpinel does not have. | Fix Fluxpinel. To go on without the fix, run `make agree` and give the reason in the commit message. |
| `make regress` prints `the test is as it was` under a test | The runtime of spinel changed, or Fluxpinel changed. | Compile the test with spinel and run it. A wrong answer there is an issue of spinel. A right answer there points to Fluxpinel. |
| `make test` prints a call from `park_audit` | A function of the runtime that Fluxpinel calls now waits for another thread. | Put the call inside `FX_UNLOCKED` (`docs/design.md`, section 3.3.5). |
| `make test` prints a line of `guideline_audit` | Spinel has a new package with a file that `lib/` has too, or the generated code now sets a hook that Fluxpinel sets. | Remove the file of `lib/`, or make the hook save and call the earlier function (`docs/guidelines/libraries.md`, rule 4, and `docs/guidelines/runtime.md`, rule 8). |
| `make regress` prints a program of `reject:` | A program of `test/reject` of spinel no longer gives the answer of CRuby under Fluxpinel. The line tells the class: `output`, `status` or `timeout`. | Fix Fluxpinel. To go on without the fix, run `make agree` and give the reason in the commit message. |

`make census` runs at the end of `make regress`. `make park-audit` runs at
the start of `make test`, and `make test` stops when it fails. Run
`make park-audit` alone to see its calls: it takes a second.

`make guideline-audit` runs at the start of `make test` too. It checks
two rules of `docs/guidelines` and needs no build:

- A file of `lib/` is not in place of a file of a package of spinel
  (`libraries.md`, rule 4).
- A hook that the compiled program sets too saves the earlier function
  (`runtime.md`, rule 8).

The hook check reads the form of the code. It finds a hook that does not
save the earlier function. It does not see whether the hook calls that
function.

A line of the output names the finding and the rule. Correct the finding.
When the rule allows it, add a line with the reason to
`tools/guideline_known.txt`. The check also fails on a line of that file
that has no finding, so such a line does not stay.

A call that `park_audit` names takes one of these forms:

- `FX_UNLOCKED(stmt)` is for a call whose result is no value of the heap.
- `FX_UNLOCKED_ROOT(stmt, root)` is for a call whose result is a value of
  the heap. `root` names the result for the collector, by the type of the
  result:
  - `SP_GC_ROOT_STR(s)` for a String (`const char *`).
  - `SP_GC_ROOT_RBVAL(v)` for an `sp_RbVal`.
  - `SP_GC_ROOT(p)` for a pointer to an object: a handle or an Array.
- A value that the code reads after the call needs a root of its own
  before the call. A collection can run while the lock is away.
- A call in `build/bop_gen_out.c` is in a generated wrapper. Add the name
  of the function to the list of `parks` in `tools/bop_gen.c`.

Other calls of the same file show the forms: `grep -n FX_UNLOCKED src/file.c`.

Two files let the work go on before a fix. Each line in them needs a
reason, and each line is work to do:

- `tools/bop_off_known.txt` keeps a wrapper off.
- `tools/shadowed_known.txt` keeps a hand-written method beside a row.

`make agree` takes a test off the agree list. The commit message then
names the test and the reason. The same run writes
`tools/reject_agree.txt`, the list of the programs of `test/reject` that
give the answer of CRuby.

## The source archive

`make dist` writes the source archive, and `make rbenv-def` writes the
definition for ruby-build from it. The file `VERSION` holds the version,
one integer.

- A second `make dist` gives an archive with another checksum. Make the
  definition from the archive that you publish.
- `make test-rbenv-archive` installs from the archive that is there
  through ruby-build, with no new `make dist`, and runs the checks of
  `make test-rbenv`.

## The host build

`make host` builds a kernel and Fluxpinel into one binary. Give the kernel,
its entries and a name for the build directory.

```sh
make host HOST=build/calc HOST_NAME=calc KERNEL=examples/calc/app.rb \
  KERNEL_MAIN=Calc.main \
  KERNEL_ENTRIES=Calc.main
```

`make host` makes the kernel C again after a change of these variables or
of a file that the kernel requires. A change of `KERNEL_MAIN` or
`HOST_LIBS` makes only the link again.

A change of spinel can break the host build and leave `make test` green.
`make test-host` builds a host and finds such a break. The examples use
other kernels: after a change of spinel that breaks the host build, build
them too.
