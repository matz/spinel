# Handover: JSON for Spinel (`json-hybrid`) — state, how to test, what's left

Not for merge: drop this commit before opening a PR. Written 2026-11-30.

## Goal and design (read `packages/json/DESIGN.md` first)

The goal is the ruby/json 2.18 API with minimal public API redesign. The
user chose design "D with a bit of B":

- **C core** (`packages/json/sp_json.c`) does the byte work: parse, string
  escape and float formatting.
- **Ruby layer** (`packages/json/json.rb`) does `JSON::State`,
  `JSON::Parser`, `JSON::Coder`, every option and every callback.
- **The "bit of B":** whole-program class lookups (`Object.const_get(runtime_string)`,
  class values, `respond_to?`) stand in for Go-style reflection.

DESIGN.md has the architecture, why A/B/C/E were rejected, and how parsing,
generation and the desugar pass work. Its known-gaps table records the user's
decisions:

- **`freeze: true`:** stays silently ignored.
- **Non-UTF-8 input:** deferred.
- **GenericObject and OpenStruct subclasses:** left out, documented.
- **Speed:** measured only near feature parity, then possibly in spinel's README.

DESIGN.md is the developer-facing doc; the user asked for proper "what, why and how" docs.

## Branch

`json-hybrid` on `fork` (tomash/spinel), 5 commits on master `f6b62cff6`
(2026-11-30). Not yet merged with newer master.

| commit | what |
|---|---|
| 03266a305 | parse options in Ruby (`JSON::Parser`); the C parser takes flags |
| 42399444a | `JSON::State` and the options walk in Ruby; C writes the leaves |
| 246409696 | `Coder`, `load`/`unsafe_load`, `JSON[]`, `Kernel#JSON`, `dump`'s options |
| c861f3cfc | ships `json/add/*` (the gem's core additions) and makes them work |
| 913f87f53 | `decimal_class` |

The branch touches the compiler, so it needs a full gate:

- `src/analyze_desugar.c`: `desugar_json_state_to_json` rewrites
  `x.to_json(arg)` into `JSON.__to_json(x, arg)`, skipping json/json.rb. It is
  registered in analyze.c before `desugar_bare_spawn`.
- `src/codegen.c`:
  - `obj_to_json_method` accepts a one-param `to_json`; there is a new `obj_to_json_arg`.
  - Regexp is in `obj_to_json_guard_cls` (`OBJ_TO_JSON_NGUARD`).
  - An Exception arm (`SP_BUILTIN_EXCEPTION || sp_is_exc_subclass_cls`) comes before the switch.
- **Removed special cases:** the old JSON.parse ones (`json_parse_ostruct_opts`,
  `emit_json_parse_call`, the OpenStruct typing in analyze_cls, the analyze.c
  `to_int` MARK_NAME loop) and the generate-options arm in codegen_call_class.c.
- **Hooks:** new hook `sp_json_symbolize_fn` (lib/sp_gc.h, lib/sp_gc.c, installed in
  spinel_rt.h `sp_json_install_hooks`). `sp_json_parse_options`,
  `sp_json_ostruct_walk` and `sp_json_ostructify` are removed from rt.h.

## What works

- **Parsing:**
  - `parse`/`parse!`/`load_file(!)`; `JSON::Parser.new(src, opts).parse`.
  - Options: `symbolize_names`, `allow_nan`, `allow_trailing_comma`,
    `allow_control_characters`, `allow_duplicate_key` and `max_nesting`, with
    CRuby's TypeError/RangeError messages.
  - `object_class`/`array_class` (OpenStruct special-cased), `create_additions`
    (+ `match_string`) and `on_load` (post-order, keys included, as 2.18).
  - `decimal_class`, except BigDecimal.
- **Generating:**
  - `generate`/`pretty_generate`/`dump` with every `State` option.
  - Layout identical to the C ext (generator.c).
  - `strict` + `as_json`, `script_safe`, `ascii_only`.
  - `NestingError` depth as in CRuby.
  - User `to_json(state)` gets the original argument; Hash subclasses keep their own `to_json`.
- **Coder:** `JSON::Coder` (strict, with an `as_json` block), `load`/`unsafe_load` with
  default options, `JSON[]`, `Kernel#JSON`.
- **json/add:**
  - `json/add/*` for core classes: Range, Regexp, Symbol, Rational, Complex,
    Struct, Exception, Time, Date, DateTime, Set and the rest.
  - The copied gem files mark their changes with `# spinel:`.
  - The bigdecimal add is still open.

## How to test

Package tests: `packages/json/test/*.rb` with `.expected` files. New on this branch:

- json_parse_on_load
- json_parse_custom_classes
- json_state_generate
- json_generate_layout_options (CRuby-checked)
- json_coder_load
- json_add_core
- json_parse_decimal_class

```sh
rm -f build/test-results/pkg.json.*.ok   # a .ok is not redone when only bin/spinel changes
make GATE_CACHE=0 OPT=-O0 $(for t in packages/json/test/*.rb; do echo build/test-results/pkg.json.$(basename $t .rb).ok; done)
```

About 46 main-corpus tests `require "json"`; run them too (`grep -l 'require "json"' test/*.rb`).
All passed as of 42399444a; later commits were only spot-checked.

### The ruby/json suite (the user asked for "a clear picture")

- **Setup:** the tooling lives in the private repo tomash/spinel-stdlib, in
  `tools/unitspec.sh` and `tools/unit_lite/`.
- **Extraction:** `tools/unit_lite/extract.rb` turns each ruby/json test
  method into one program. That gives 173 programs in `build/unit/ex-json`,
  with ruby/json pinned under `~/src/ref`; see that repo's docs/STATUS.md.
- **Classification:** spinel's `tools/rubyspec/run.sh` classifies each program as
  PASS/FAIL/ERROR/REJECT, or HARNESS-SKEW when CRuby itself fails the extracted form.

Full runs got killed at the 2 h background limit on the 2-core box, so I ran
it in chunks of 30. The chunks resume, and the script waits for the CPU to drop
below 76 °C:

```bash
#!/bin/bash
# LABEL=base|branch SPROOT=<spinel checkout> SPINEL=<spinel wrapper> CORES=0-1 ./jchunks.sh
set -u
ROOT=~/projects/spinel-stdlib
EX=$ROOT/build/unit/ex-json
OUT=$ROOT/build/unit/$LABEL; mkdir -p $OUT
ls $EX/*.rb | sort > $OUT/all
split -l 30 -d $OUT/all $OUT/chunk-
for list in $OUT/chunk-*; do
  n=${list##*-}
  [ -s $OUT/part-$n.tsv ] && continue
  until [ "$(sensors | awk '/Package id/ {gsub(/[+°C]/,"",$4); print int($4)}')" -lt 76 ]; do sleep 30; done
  d=$OUT/ex-$n; rm -rf $d; mkdir -p $d
  while read f; do cp "$f" $d/; done < $list
  for f in $EX/*; do case $f in *.rb) ;; *) [ -f "$f" ] && cp "$f" $d/ ;; esac; done
  ( cd $SPROOT && REF_RUBY=$HOME/.asdf/installs/ruby/4.0.7/bin/ruby RUBYSPEC_JOBS=2 SPINEL=$SPINEL GATE_CACHE=0 \
      taskset -c $CORES bash tools/rubyspec/run.sh $d $OUT/part-$n.tsv.tmp ) > $OUT/run-$n.log 2>&1
  mv $OUT/part-$n.tsv.tmp $OUT/part-$n.tsv
done
cat $OUT/part-*.tsv > $OUT/all.tsv
cut -f2 $OUT/all.tsv | sort | uniq -c
```

The `SPINEL` wrapper adds `-I` for each package directory and runs the chosen
`bin/spinel` under `timeout 300`. It needs the timeout:
`json_parser_test__test_parse_bigdecimals` and `test_parse_big_integers` take
over 180 s to compile with master's old bigdecimal package; see #13072. That
should go away once the bigdecimal reland (matz/spinel#13087) merges.
On 16 cores, drop the chunking: raise `RUBYSPEC_JOBS` and run all 173 programs at once.

**Partial results:** chunks 00–04, 150 of 173 programs, with master `f6b62cff6` as base:

| | PASS | FAIL | ERROR | REJECT | HARNESS-SKEW |
|---|---|---|---|---|---|
| base | 6 | 9 | 27 | 90 | 18 |
| branch (913f87f53) | 20 | 15 | 29 | 68 | 18 |

- **Why FAIL and ERROR went up:** 22 programs moved out of REJECT, and some of
  them now compile and get further.
- **Not yet done:** chunk 05 (23 programs) and categorizing what is left.

## What's left, in order

1. **Merge current master into `json-hybrid`** and run `make gate`
   (`ASDF_RUBY_VERSION=4.0.9 make gate`). Then re-run the JSON package tests and
   the 46 json-requiring corpus tests.
2. **Run the whole ruby/json suite**, base (master) against branch, on the merged tree.
   Categorize the remaining FAIL, ERROR and REJECT results (generator vs parser
   vs harness, and the compiler limitation behind each REJECT).
3. **Fill DESIGN.md's `## Status` section** (now TODO) with that table and
   the categories.
4. **After matz/spinel#13087 merges:**
   - Add a test for `decimal_class: BigDecimal`. `Loader#__decimal` already
     tries `BigDecimal(v)`, but it has never been compiled because of the old
     package's compile time.
   - Consider porting `json/add/bigdecimal`.
5. **Open the PR on matz/spinel** with the repo template: `make gate` lines;
   `.expected` checked against CRuby 4.0 with `--enable-frozen-string-literal`.
   - **Timing:** the user wants one open PR at a time, so not while #13087 is under review.
   - **CodeRabbit:** it reviews every PR; answer in one batched comment.
   - **PR body:** update it with `gh api -X PATCH`.
6. **Later, near parity:** measure speed against CRuby's json and possibly update
   spinel's README; the user decided this.

## Gotchas found along the way

- **Errors from package Ruby:** raising errors from package Ruby needs the
  `::JSON::` prefix (`::JSON::GeneratorError`).
- **New C functions in sp_json.c:** rebuild `packages/json/sp_json.o`, or linking fails.
- **Class values:** `respond_to?(:new)` on a class value answers false, so
  `decimal_class` tries `try_convert`, then `BigDecimal(v)`, and `new` last.
- **`Struct.json_create`:** classes made with `Struct.new` don't inherit it,
  so `Loader` builds Struct subclasses directly.
- **Core exceptions:** `const_get` of a core exception class fails, hence the
  `__core_exception` table in Loader.
- **`Symbol#to_json` and `Regexp#to_json`:** the builtins drop the state, so the walk
  uses `as_json` for them; see `json/add/symbol.rb`.
- **`pretty_generate`:** always uses the Ruby State walk. The C fast path
  mis-indented add-on output.
- **Forwarder methods:** a `to_json(...)` forwarder typed with a State param
  broke the C hook, which is why `obj_to_json_method` was extended.
- **The user's constraints:**
  - keep the CPU below 80 °C;
  - never SIGSTOP a background job;
  - no `pkill -f` patterns that match their own command line;
  - force-push is denied;
  - push to `fork`, not `origin`.
