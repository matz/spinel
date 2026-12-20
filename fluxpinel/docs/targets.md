# The targets

A target is a small real app. The work makes one target run, then the
next. The roadmap issue has the list of the targets and their state.
This page has the results, the numbers and the causes of the open
problems. Each set of numbers has its date and its commit.

## 1. The measurement

`make measure` builds and runs each program of
`tools/measure_programs.tsv`. It tells if the output agrees with CRuby.
It also tells the time and the peak memory of the run, and the time of
the build.

`make measure` runs a program in these forms:

| Form       | What runs                                                      |
|------------|----------------------------------------------------------------|
| `cruby`    | CRuby                                                          |
| `interp`   | the interpreter alone                                          |
| `select`   | the binary of `xpin compile --select`                          |
| `classes`  | the binary of `xpin compile --select --ext-class LIST`         |
| `declared` | the binary of a build where the author names the native part   |

## 2. A script that prints a CSV file as a table

- Source: `test/targets/csvtable/table.rb` (8 lines, 4 lines of
  input).
- Gems: terminal-table, unicode-display_width, unicode-emoji.

Results (2026-12-20, 563616f729):

| Form      | Output         | Run            | Build  | Binary  | What the interpreter runs |
|-----------|----------------|----------------|--------|---------|---------------------------|
| `cruby`   |                | 0.09 s, 16 MB  |        |         |                           |
| `interp`  | same as CRuby  | 0.07 s, 16 MB  |        |         | all of the app            |
| `select`  | same as CRuby  | 0.02 s, 16 MB  | 40 s   | 14.7 MB | all of the app            |
| `classes` | same as CRuby  | 0.02 s, 23 MB  | 66 s   | 20.6 MB | 4 places                  |

The input is too small to show a difference in speed.

The list of the `classes` form is
`Unicode::DisplayWidth,Unicode::Emoji`. The interpreter runs these 4
places:

- The unicode-emoji gem has 1 `autoload` with a path that it makes at
  run time.
- The unicode-display_width gem reads the constants of that file in 3
  places.

Open problem: in the `select` form, the interpreter runs all of the
app.

- Cause: a build with no list lets the interpreter call each public
  method of each class. Thus `spinel` compiles a method that the app
  does not call.
- `spinel` refuses one such method: `Style.defaults=` of the
  terminal-table gem (`lib/terminal-table/style.rb`, line 276).
- The build tells the classes to put in a list. A build with no list
  needs a change of the compiler.

## 3. logq

- Source: `examples/logq`. The app reads a log of 1 million lines.
  Then it runs a query script that it reads with `load`.
- The `errors` query selects and counts the rows with the methods of
  the library.
- The `per_row_block` query calls a block of the script for each row.

Results (2026-12-20, 563616f729):

| Query           | `cruby`         | `interp`        | `declared`      |
|-----------------|-----------------|-----------------|-----------------|
| `errors`        | 2.58 s, 215 MB  | 9.20 s, 595 MB  | 1.40 s, 481 MB  |
| `per_row_block` | 2.50 s, 208 MB  | 6.71 s, 904 MB  | 4.04 s, 721 MB  |

The `interp` form and the `declared` form give the same output as
CRuby.

Open problem: the binary of the `select` form stops at run time.

- The build gives 3 places to the interpreter.
- Cause: a compiled `instance_eval` does not change the `self` of a
  block of the interpreter side (`lib/spinel_rt.h`).

Open problem: the memory is 2 to 4 times that of CRuby. There are 2
causes.

The first cause is the garbage between two collections.

- After a collection, the next collection starts when the app has
  allocated as many bytes again as the bytes that stay in use.
- The app holds about 300 MB after the load. The `per_row_block` query
  makes one Hash for each row. Thus about 300 MB of garbage can stay.
- The environment variable `SPINEL_GC_HEADROOM_KB` sets a limit for
  such garbage. See [app_guide.md](app_guide.md), section 3.10.

The numbers below are from a program that loads the log and runs the
query with the block one time (2026-12-20, 8651ab0664):

| `SPINEL_GC_HEADROOM_KB` | A binary of Spinel alone | The interpreter alone |
|-------------------------|--------------------------|-----------------------|
| not set                 | 712 MB, 1.08 s           | 912 MB, 6.16 s        |
| 131072                  | 515 MB, 1.09 s           | 578 MB, 6.29 s        |
| 32768                   | 347 MB, 1.45 s           | 392 MB, 6.88 s        |

CRuby uses 233 MB for the same program.

The second cause is the size of the data that stays in use.

- After the load alone, the peak memory is 172 MB with CRuby, 434 MB
  with a binary of Spinel alone, and 535 MB with the interpreter alone.
- A binary of Spinel alone has no part of Fluxpinel. Thus most of the
  difference from CRuby comes from the runtime (`lib/`).
- An Array of the interpreter uses 16 bytes for each element. A typed
  Array of compiled code uses 8 bytes.

## 4. The tests of Spinel

`make regress` runs the tests of Spinel with the interpreter alone. The
list of the tests that give the same output as CRuby has 12,763 tests
(2026-12-17, d0fb732e8c).

`spinel` refuses 691 tests of Spinel. `xpin compile` makes each of them
a binary where the interpreter runs all of the app. For 521 of them,
the output of the binary is the same as CRuby (2026-12-17, d0fb732e8c).
