# Development

This document gives the work flow of Fluxpinel development. For the build
of Fluxpinel alone, see the README. For the design, see
[design.md](design.md).

## The spinel checkout

Fluxpinel builds against one spinel checkout. `SPINEL` names it.

- `make deps` fetches spinel into `deps/spinel` and builds it there.
  `SPINEL` names this checkout by default.
- To work on spinel too, use a checkout of your own. Set `SPINEL` in
  `config.mk`. Git does not track `config.mk`.

```make
SPINEL = $(HOME)/work/spinel
```

`SPINEL_COMMIT` holds the pin: the spinel commit that Fluxpinel uses. The
checkout must be at the pin, or `make` stops. Pass `SPINEL_PIN=0` to use
another commit for one run.

`--irb-port` needs a Reline that runs on a socket. Set `GEM_DIRS_FIRST` in
`config.mk` to the lib directory of that Reline. Without it, `make test`
skips the case of `--irb-port` and its last line counts the skip.

```make
GEM_DIRS_FIRST = $(HOME)/work/ruby/reline/lib
```

The runtime API of spinel is internal and changes often. The pin makes each
update of spinel an explicit step.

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
  answers. After a move of the pin that changes the version, the test
  stops and names the version: change the `Gemfile` and run `make gems`.
- `make libs` fills `deps/libs`. `make deps` and `make upgrade_spinel` run
  it.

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
| `make test` | runs `test/m2` and `test/m3` under CRuby and Fluxpinel, and `test/console` through the console of both, plain and under GC stress, then the cases of the command line in `test/cli/cases.rb` and the sessions of IRB in `test/irb`, and IRB on a pseudo terminal (`test/irb_tty.rb`) | about 2 minutes |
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
after a change of the pin and after a change that makes more spinel tests
pass. Run `make oracle` to find a defect of spinel.

`make regress`, `make agree` and `make oracle` need Fluxpinel in the
promote mode, which is the default (`INT_OVERFLOW`). They stop on a build
of another mode.

### CI

`.github/workflows/ci.yml` has four jobs. The steps that each job needs
first (the tools, the libraries, the pinned spinel and the build) are in
`.github/actions/setup`.

- `spinel` runs on a push and a pull request to master, on Linux and on
  macOS. It builds the pinned spinel and saves the build in the cache.
  With the build in the cache, it only looks for it.
- `check` starts after `spinel`, on Linux and on macOS. Each group of
  checks is a job of its own, so the groups run at the same time:

  | Group | Checks |
  |---|---|
  | `test` | `make test`, `make regress`, and `make test-valgrind` on Linux |
  | `host` | `make test-host`, `make test-embed` |
  | `xpin` | `make test-xpin` |
  | `install` | `make test-install`, `make test-bootstrap` |
  | `rbenv` | `make test-rbenv` |

  Add a check to the group whose time it changes least, or make a group
  for it. `test/xpin.rb` runs its sections in threads, one for each
  project, as a build uses one processor.
- `spinel-master` runs each week and on a manual start. It runs the same
  checks on the master of spinel with `SPINEL_PIN=0`. A failure tells that
  a change of spinel breaks Fluxpinel before the pin moves.
- `roundhouse` runs each week and on a manual start, on the pinned spinel.
  It runs `make roundhouse` and `make test-roundhouse` on the pinned
  Roundhouse, then `make upgrade_roundhouse` on the main of Roundhouse.
  A failure in the first two steps comes from Fluxpinel. A failure in the
  last step tells that a change of Roundhouse breaks the blog.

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

The workflow runs the oracle each week on the master of spinel (the job
`oracle`).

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

## Follow the master of spinel

`make upgrade_spinel` moves the pin to the master of spinel.

1. It stops when the spinel checkout has changes, untracked files
   included.
2. It fetches the branch master from `SPINEL_URL`.
3. In `deps/spinel`, it checks out that commit. In a checkout of your own,
   it moves the branch master forward. It stops on any other branch and
   when master cannot move forward.
4. It builds spinel.
5. It writes the new commit to `SPINEL_COMMIT`.
6. It runs these checks:
   - `make`
   - `make test`
   - `make test-host`
   - `make regress`

The command does not commit. When it succeeds, do these steps:

1. Run `make agree`.
2. Read the tests that the list lost. A test that agreed before must
   still agree, or the commit message gives the reason.
3. Commit `SPINEL_COMMIT` and `tools/oracle_agree.txt`. Give the count of
   the list in the commit message.

A change of the pin is a commit of its own. When the new spinel needs a
change of Fluxpinel, put that change in the same commit.

When a check fails, the checkout and `SPINEL_COMMIT` stay at the new
commit. The message gives the old pin. Fix Fluxpinel there, or go back:

```sh
git checkout SPINEL_COMMIT
git -C $SPINEL checkout --detach <the old pin>
make -C $SPINEL
```

Before the next `make upgrade_spinel`, put your checkout on the branch
master again: `git -C $SPINEL switch master`.

### Each night

The master of spinel moves by about a hundred commits a day. Run
`make check-spinel-master` each night (a cron line or a systemd timer) to
know what the next pin move meets, and which commit of spinel brought it.

1. It clones spinel into `deps/spinel-master` the first time, with its
   history, and fetches master into it. The pinned checkout stays as it
   is.
2. It builds spinel there, then Fluxpinel on it with `SPINEL_PIN=0`
   under `build/master/fx`, from nothing.
3. It runs `make all`, `make test`, `make test-host` and `make regress`.
4. It appends one line to `SPINEL_MASTER_REPORT` (`build/master/report.md`
   by default): the date, the commit of spinel, and green, or the target
   that failed. The commit of the last green run stays in
   `build/master/good`.
5. When a target fails, it bisects spinel with `git bisect run`, and the
   line names the first bad commit. The bisect starts at the last green
   commit or at the pin (`SPINEL_COMMIT`), the nearer ancestor of master.
   Each step builds spinel and Fluxpinel again, so the bisect of a day of
   commits takes about half an hour.

Read the line in the morning. A removed or renamed function of the
runtime is a change of Fluxpinel; a table or a thunk of `--ext-class` that
does not answer as `docs/spin.md` of spinel says is an issue of spinel.
Move the pin on a green day.

### When a change of spinel breaks a check

Fluxpinel calls the functions of the runtime of spinel, reads its builtin
table and runs its tests. A change of spinel breaks Fluxpinel in one of
the ways below. Find the line by the symptom.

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

`make census` runs at the end of `make regress`.

Two files let the work go on before a fix. Each line in them needs a
reason, and each line is work to do:

- `tools/bop_off_known.txt` keeps a wrapper off.
- `tools/shadowed_known.txt` keeps a hand-written method beside a row.

`make agree` takes a test off the agree list. The commit message then
names the test and the reason.

## Follow the main of Roundhouse

`ROUNDHOUSE_COMMIT` pins Roundhouse for the blog with a console (see
[design.md](design.md), section 5.4). Run `make roundhouse` and
`make test-roundhouse` after a change of the pin of spinel.

Campfire is a second application on the same pins (design.md, section
5.4.7). After a change of the pin of spinel or of Roundhouse, run
`make campfire` and `make test-campfire` also. The build takes about 35
minutes, and no workflow runs it.

`make upgrade_roundhouse` moves the pin to the main of Roundhouse.

1. It stops when `deps/roundhouse` has changes.
2. It fetches the branch main and writes its commit to
   `ROUNDHOUSE_COMMIT`.
3. It runs `make roundhouse` and `make test-roundhouse`.

The command does not commit. When it succeeds, commit `ROUNDHOUSE_COMMIT`.
When it fails, the message gives the old pin.

The main of Roundhouse follows the master of spinel. When spinel refuses
the `main.rb` of a new Roundhouse, move the pin of spinel first: run
`make upgrade_spinel`, then `make upgrade_roundhouse`.

## A release

A release is a tag, a source archive and a definition for ruby-build. The
file `VERSION` holds the version, one integer. The steps below are for
version 1.

1. Make the tag `v1` on a commit of master and push it.
2. Wait for the workflow `Release` (`.github/workflows/release.yml`).
3. Publish the draft release `v1` on GitHub.
4. Merge the pull request "The definition of fluxpinel-1 for ruby-build".

```sh
git tag v1
git push origin v1
```

The workflow does these steps for the tag:

- It stops when the tag is not `v` and the content of `VERSION`.
- It runs `make dist` one time. A second run gives an archive with
  another checksum, so each later step reads the same archive.
- It installs from the archive through ruby-build and runs the checks of
  `make test-rbenv` (`make test-rbenv-archive`).
- It makes the release `v1` as a draft, with
  `build/dist/fluxpinel-1.tar.gz`.
- It runs `make rbenv-def`, which writes `share/ruby-build/fluxpinel-1`
  with the SHA-256 of the archive, and opens a pull request with the
  file.

Publish the release before the merge: the definition names the URL of
the archive of the release. `rbenv install fluxpinel-1` works after both.

A manual start of the workflow makes no release and no pull request. The
archive and the definition are artifacts of the run. Use it to try the
steps before a tag.

The pull request needs the setting "Allow GitHub Actions to create and
approve pull requests" of the repository. With the setting off, take the
definition from the artifact of the run and commit it.

For the next release, add 1 to `VERSION` in a commit of its own before
step 1.

The same steps by hand, on a checkout with no change:

```sh
make dist
make test-rbenv-archive
gh release create v1 build/dist/fluxpinel-1.tar.gz
make rbenv-def
git add share/ruby-build/fluxpinel-1
```

## The host build

`make host` builds a kernel and Fluxpinel into one binary. Give the kernel,
its entries and a name for the build directory.

```sh
make host HOST=build/logq HOST_NAME=logq KERNEL=examples/logq/app.rb \
  KERNEL_MAIN=Logq.main \
  KERNEL_ENTRIES=Logq.main,Logq.all,Logq.where,Logq.slower,Logq.where_block,Logq.top,Logq.count_by
```

`make host` makes the kernel C again after a change of these variables or
of a file that the kernel requires. A change of `KERNEL_MAIN` or
`HOST_LIBS` makes only the link again.

A change of spinel can break the host build and leave `make test` green.
`make test-host` builds a host, so `make upgrade_spinel` finds such a
break. The examples use other kernels: after a change of the pin, build
them too.
