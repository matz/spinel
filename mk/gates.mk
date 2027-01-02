# ---- Developer gates ----
.PHONY: \
	alloc-diff alloc-report-test arch-kpi-check arch-kpi-report arity-spec-check arm-check-test \
	bop-arity-check-test bop-callbacks-check bop-callbacks-test bop-features-check-test bop-share-check-test \
	builtin-method-tables-check builtin-method-tables-regen c-costs check cident entry-names-check \
	frontend-include-check frontend-link-check gate gate-bench gate-costs gate-full gate-legs gate-optcarrot gate-rubyboy gate-test gate-tool-test \
	hooks imemo-shadow-corpus imemo-shadow-test implied-calls-test incremental-bench incremental-test \
	line-map-check lower-rows-check magic-comment-test method-table-check node-fields-check \
	plan-check-test poly-cold-test repr-check-test repr-diff route-audit run-scale-test c-scale-test runtime-gvar-check \
	scale-test shadow-check share-spec-check signal-default-test source-marker-test spin-check \
	test-run timing-test traits-check-test ty-setter-check unit-stability-test value-origin-test value-pos-test
.PHONY: cext-header-test
cext-header-test:
	@CC="$(CC)" sh test/cext/header-test.sh

#
# `test`, `bench` and `optcarrot` only READ the compiler binaries and
# write to disjoint build/ dirs, so they run concurrently as parallel
# prerequisites. Every recursive $(MAKE) is `+`-prefixed so the jobserver
# fd is inherited; none pass an explicit -j (which would force a sub-make
# to spawn its own pool → oversubscription).

# Fast pre-commit: rebuild the compiler and run the suite. OPT=-O1 compiles
# the spinel_rt.h-heavy per-test C ~3x faster than -O0 (the optimizer prunes
# the 800+ unreferenced static fns before codegen). Skips bench/optcarrot --
# run `make gate` before pushing for those.
check:
	+@$(MAKE) --no-print-directory all
	+@$(MAKE) --no-print-directory test OPT=-O1
	+@$(MAKE) --no-print-directory alloc-report-test
	+@$(MAKE) --no-print-directory infer-test
	+@$(MAKE) --no-print-directory respond-to-audit
	+@$(MAKE) --no-print-directory gen-respond-to-tables-test
	+@$(MAKE) --no-print-directory boxed-methods-check
	+@$(MAKE) --no-print-directory ty-setter-check
	+@$(MAKE) --no-print-directory node-fields-check
	+@$(MAKE) --no-print-directory route-audit
	+@$(MAKE) --no-print-directory entry-names-check
	+@$(MAKE) --no-print-directory arch-kpi-check
	+@$(MAKE) --no-print-directory spin-check

# tools/gen_respond_to_tables.rb's own unit tests (dedup, false-positive
# exclusion, the Proc/Range/Symbol/Exception self-checks' failure paths)
# and a regression test that executes the Makefile's own
# lib/spinel_rt_responds_generated.h recipe (with the generator swapped
# for a command that fails the same way a real self-check failure does)
# to prove it fails closed rather than silently overwriting a good header
# with empty output. Neither file has CRuby-comparable runtime behavior
# of its own, so this runs here rather than as a test/*.rb corpus entry.
gen-respond-to-tables-test: lib/sp_poly_cold.c
	ruby tools/gen_respond_to_tables_test.rb
	ruby tools/gen_respond_to_tables_makefile_test.rb

# The IO, Thread, Mutex, ConditionVariable and Queue rows of
# src/builtin_ops.c against the respond_to? lists a boxed receiver answers
# from, with a known-gap list that only shrinks (tools/boxed_methods_check.rb).
.PHONY: boxed-methods-check
boxed-methods-check:
	ruby tools/boxed_methods_check.rb
	ruby tools/boxed_methods_check_test.rb
gate-props: boxed-methods-check

# Each name in a boxed IO's respond_to? lists runs on a boxed IO: one probe
# program under bin/spinel and the reference Ruby, with a known-gap list
# that only shrinks (tools/boxed_arms_check.rb).
.PHONY: boxed-arms-check
boxed-arms-check: $(SPINEL) $(SP_RT_LIB)
	ruby tools/boxed_arms_check_test.rb
	REF_RUBY="$(REF_RUBY)" ruby tools/boxed_arms_check.rb
gate-props: boxed-arms-check

# Cross-checks sp_poly_responds_builtin's per-class method tables
# (lib/spinel_rt.h) against src/builtin_ops.c's bop_rows, the actual
# dispatch registry, so the two cannot drift silently again the way they
# did before this target existed (tools/respond_to_audit.rb has the full
# story and its scope's limits).
respond-to-audit: $(SPINEL) $(SP_RT_LIB)
	@ref_ruby="$(REF_RUBY)"; [ -n "$$ref_ruby" ] || ref_ruby=ruby; \
	if ! command -v "$$ref_ruby" >/dev/null 2>&1; then echo "respond-to-audit: skipped (needs $$ref_ruby)"; exit 0; fi; \
	SPINEL=$(SPINEL) "$$ref_ruby" tools/respond_to_audit.rb --ref "$$ref_ruby"

# SPINEL_ALLOC_REPORT / SPINEL_ALLOC_SITES (#1336): the site is an address, so
# assert the line SHAPE rather than a snapshot -- per-type lines without the
# sites gate, `site;type` lines with it, and the program's own output either way.
# The class facts (#8530) held against CRuby: every program class a CRuby
# run of a test sees as a call's receiver must be in that call site's fact,
# or a consumer may drop the arm the call needs (#8720). Not in the gate.
.PHONY: cls-fact-check
cls-fact-check: $(SPINEL)
	@sh tools/cls_fact_check.sh $(TESTS)

# Inference properties the stdout comparison cannot see: a boxed slot still
# prints the right answer, so a type regression here is invisible to `make
# test`. Assert the emitted C signature directly, the way rbs-seed-test does
# for seeds.
#
# Every fixture in test/infer/*.rb is also built and run by tools/infer_test.sh
# (TESTS is `test/*.rb`, which does not reach test/infer/), so a fixture whose
# C names the right types but fails to compile or raises still fails the leg.
STR_SLOT_RE = sp_String[[:space:]]*\*
.PHONY: infer-test
infer-test: $(SPINEL) $(SP_RT_LIB) $(if $(RBS_EXTRACT_TARGET),rbs-seed-extractor)
	@SPINEL="$(SPINEL)" CC="$(CC)" RBS_INC="$(RBS_INC)" RBS_EXTRACT_TARGET="$(RBS_EXTRACT_TARGET)" \
	  SPINEL_INT_BITS="$(SPINEL_INT_BITS)" FFI_AVAILABLE="$(FFI_AVAILABLE)" OPENSSL_AVAILABLE="$(OPENSSL_AVAILABLE)" \
	  INFER_JOBS="$(INFER_JOBS)" NPROC="$(NPROC)" sh tools/infer_test.sh

# SP_COLLECT_ERRORS recovers from an unsupported construct with a longjmp, and
# has to put back everything the abandoned unit was pointing at. The globals it
# missed pointed INTO that unit's stack frame, so the next unit's emission read
# a dead frame: a SIGSEGV whose site moved with the optimization level, and,
# short of that, a later method silently emitted with the wrong return
# convention. Both are checked here (#4141). The seal, which
# runs before any unit is emitted, reports every refusal it finds under
# SP_COLLECT_ERRORS instead of stopping at the first (#8328); the one-String
# mode has no seal, and takes that program, so its checks run in the two
# representations alone. tools/refusals.sh then compares
# every message test/reject/ and test/collect/ print, in both overflow modes,
# with test/collect/refusals.expected.
collect-errors-test: $(SPINEL)
	@SPINEL="$(SPINEL)" sh tools/collect_errors_test.sh

# The refusals the corpus prints (tools/refusals.sh --corpus): only the
# programs that refuse are listed. It compiles the whole corpus twice, so it
# is its own target rather than part of collect-errors-test.
refusals-corpus-test: $(SPINEL)
	@tools/refusals.sh --corpus

# The signal checks wait for the program (waitfor polls up to 10s, stopping
# when the program dies) instead of sleeping a second: under the gate's load
# a new binary can take longer than that to start.
alloc-report-test: $(SPINEL) $(SP_RT_LIB)
	@SPINEL='$(subst ','\'',$(SPINEL))' CC='$(subst ','\'',$(CC))' \
	  CFLAGS='$(subst ','\'',$(CFLAGS))' SP_RT_LIB='$(subst ','\'',$(SP_RT_LIB))' \
	  LDFLAGS='$(subst ','\'',$(LDFLAGS))' PLATFORM_LIBS='$(subst ','\'',$(PLATFORM_LIBS))' \
	  GC_FLAGS='$(subst ','\'',$(GC_FLAGS))' \
	  sh tools/alloc_report_test.sh

# spin end-to-end: scaffold/path-dep/git-dep/lock/vendor/offline/test,
# hermetic under a mktemp dir (tools/spin_e2e.sh).
# cident: every corpus program's C is byte-identical to <REF>'s (#7100's
# restructuring keeps this at 0 differing for every commit). The reference
# C is cached under build/cident/<sha>/.  Usage: make cident REF=HEAD~1
REF ?= HEAD~1
source-marker-test: $(SPINEL)
	@tools/source_marker_check.sh

# Magic comments from each file's own parse (#9898): a non-UTF-8 source
# encoding and a `frozen_string_literal: false` pragma warn and are ignored.
magic-comment-test: $(SPINEL)
	@tools/magic_comment_check.sh

# Each require's LoadNode carries the file its own
# call loads, the libraries CRuby has at boot come first in load order, and
# each required file's top level runs at its require, once; what graph mode
# does not compile yet it refuses by name (#9898). make test runs it.
.PHONY: load-graph-test
test-run: load-graph-test decl-test
load-graph-test: $(SPINEL)
	@tools/load_graph_check.sh

# The parser's warnings at compile time, -w's under -w (tools/parse_warnings_check.sh).
.PHONY: parse-warnings-test
test-run: parse-warnings-test
parse-warnings-test: $(SPINEL)
	@tools/parse_warnings_check.sh

# RUBY_PLATFORM is probed alike with MSYS_NO_PATHCONV=1 under SPINEL_SHELL
# (tools/platform_probe_check.sh).
.PHONY: platform-probe-test
test-run: platform-probe-test
platform-probe-test: $(SPINEL)
	@tools/platform_probe_check.sh

# A parse error as CRuby with Prism prints it: the source lines, the `^~~`
# underline, a repeated message once, color only on a terminal
# (tools/parse_errors_check.sh).
.PHONY: parse-errors-test
test-run: parse-errors-test
parse-errors-test: $(SPINEL)
	@tools/parse_errors_check.sh

# Standalone compiler-free LIR core unit test: links ONLY lir.o, lir_plan.o,
# lir_emit.o, sp_buf.o, sp_xalloc.o, and lir_unit_test.o (zero types.o,
# builtin_ops.o, analyze*.o, or codegen*.o) to enforce the air-gap boundary.
LIR_CORE_OBJS = build/csrc/lir.o build/csrc/lir_plan.o build/csrc/lir_emit.o build/csrc/sp_buf.o build/csrc/sp_xalloc.o
LIR_STRICT_CFLAGS = $(CFLAGS) $(SPINEL_DEPFLAGS) -Isrc -Wall -Wextra -Wshadow -Wmissing-prototypes -Werror=return-type -Werror=implicit-function-declaration
$(filter build/csrc/lir%.o,$(LIR_CORE_OBJS)): build/csrc/%.o: src/%.c src/lir.h src/sp_buf.h src/sp_xalloc.h | build/csrc
	$(CC) $(LIR_STRICT_CFLAGS) -c $< -o $@
build/csrc/lir.o build/csrc/lir_plan.o: src/lir_internal.h
build/csrc/lir_unit_test.o: tools/lir_unit_test.c src/lir.h src/sp_buf.h src/sp_xalloc.h | build/csrc
	$(CC) $(LIR_STRICT_CFLAGS) -c $< -o $@
build/lir-unit-test: $(LIR_CORE_OBJS) build/csrc/lir_unit_test.o
	$(CC) $(CFLAGS) $^ -lm -o $@
.PHONY: lir-unit-test
lir-unit-test: build/lir-unit-test
	@tools/lir_unit_check.sh
gate-props: lir-unit-test

# Architectural boundary checks for LIR (#20000): core air gap, zero Ruby
# method-name string compares in codegen_lir_lower.c, zero LIR-only Layer 1 decisions,
# and monotonic C-text rewrite pass ceiling.
.PHONY: lir-boundaries-check
lir-boundaries-check:
	@ruby tools/lir_boundaries_check.rb
	@ruby tools/lir_boundaries_check_test.rb >/dev/null
gate-props: lir-boundaries-check

# End-to-end --lir verification against CRuby output, .steps coverage, bisect
# decision logs, both overflow modes, and GC stress.
.PHONY: lir-test
lir-test: $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB)
	@tools/lir_test.sh
gate-props: lir-test

# The scope each local variable node, parameter and block-local is declared in
# (its `decl`, from Prism's scope nesting): test/decl/NAME.decl, written by
# tools/decl_check.sh --write. make test runs it.
.PHONY: decl-test
decl-test: $(SPINEL)
	@SPINEL=$(SPINEL) tools/decl_check.sh

# SIGINT with no trap: an Interrupt in the main thread (test/signal_default_interrupt.rb),
# and when nothing rescues it the ensure runs and the process ends by SIGINT, a parent reads 130 (#7202).
signal-default-test: $(SPINEL) $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@SPINEL='$(subst ','\'',$(SPINEL))' SPINEL_TIMEOUT='$(subst ','\'',$(SPINEL_TIMEOUT))' \
	  TIMEOUT10='$(subst ','\'',$(TIMEOUT10))' sh tools/signal_test.sh default

# #9222, on demand (a run whose outcome is down to where a signal lands is not
# a gate's): the reporter's allocating loop, 20 times, has to answer as CRuby
# every time; a SIGINT reaches a program blocked in gets on a pipe.
signal-safe-test: $(SPINEL) $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@SPINEL="$(SPINEL)" SPINEL_TIMEOUT="$(SPINEL_TIMEOUT)" sh tools/signal_test.sh safe

timing-test: $(SPINEL)
	@tools/timing_check.sh

# #7237: the tree-only desugar passes the fixpoint skips still change nothing
# when run (the shadow schedule, SP_SHADOW_GEN)
shadow-check: $(SPINEL)
	@tools/shadow_check.sh

plan-check-test: $(SPINEL)
	@sh tools/plan_check_test.sh
	@tools/plan_check.sh

# #10866 step 1: the reads of the method tables made outside call_target, over
# the corpus, with each family's sites (`make gate` runs it as gate-method-table)
method-table-check: $(SPINEL)
	@tools/method_table_check.sh

repr-check-test: $(SPINEL)
	@tools/repr_check.sh

# arm-check (#7483): the per-arm facts the analysis records against the
# typing codegen runs for a block body under one arm's parameter type
arm-check-test: $(SPINEL)
	@tools/arm_check.sh

# run-scale (#7501, item 4): each shape under test/run_scale/ runs at two
# sizes under SPINEL_ALLOC_REPORT, and the bytes it allocates may grow by no
# more than its first line allows (#7482's program: not with the number of
# calls). It runs programs, so it is not part of `make gate`.
run-scale-test: $(SPINEL) $(SP_RT_LIB)
	@tools/run_scale.sh $(SPINEL)

# c-scale: each shape under test/c_scale/ is compiled to C with and without
# its lines marked `#+`, and the C may grow by no more than its first line
# allows: a Symbol no code calls doubled an application's C while every
# program still gave its answers. Compiles only, a few seconds.
c-scale-test: $(SPINEL)
	@tools/c_scale.sh $(SPINEL)

# The sharing verifier has its own focused corpus and conflict ratchet.
.PHONY: share-verify-test
share-verify-test: $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB) $(BUNDLED_NATIVE_OBJS) $(BUNDLED_NATIVE_MT_OBJS)
	@ruby tools/share_verify.rb


cident: $(SPINEL)
	@tools/cident.sh $(REF)

# The cost tools (#7501): this tree's compiler against REF_SPINEL, another
# tree's bin/spinel, over COST_PROGS (by default the corpus and the
# benchmarks). repr-diff compares each slot's representation, c-costs the
# copies, boxings, out-of-line dispatches and GC roots in the C, inside
# loops and out, and alloc-diff runs both builds and compares what they
# allocate. Usage: make repr-diff REF_SPINEL=../base/bin/spinel
COST_PROGS ?= $(wildcard test/*.rb benchmark/*.rb)
repr-diff c-costs alloc-diff: $(SPINEL)
	@[ -n "$(REF_SPINEL)" ] || { echo "usage: make $@ REF_SPINEL=<another tree>/bin/spinel [COST_PROGS='test/a.rb ...']" >&2; exit 2; }
	@tools/$(subst -,_,$@).sh $(REF_SPINEL) $(SPINEL) $(COST_PROGS)

spin-check: bin/spin
	@tools/spin_e2e.sh bin/spin

# Full pre-push gate: test || bench || optcarrot in parallel.
gate:
	+@$(MAKE) --no-print-directory all $(SPINEL_TIMEOUT)
	+@$(MAKE) --no-print-directory gate-legs
	@echo "gate: ALL GREEN"

hooks:
	git config core.hooksPath tools/hooks

# tools/gate.rb in a throwaway repository (test/gate-tool). Not a gate leg:
# it needs a Ruby 4.0 (GATE_RUBY or PATH) and is skipped without one.
gate-tool-test:
	@r=$$(sh tools/gate-ruby) || { echo "gate-tool-test: skipped (no Ruby 4.0 or later; set GATE_RUBY)"; exit 0; }; \
	"$$r" test/gate-tool/gate_test.rb

# The gate without the result cache: every program compiled and run.
gate-full:
	+@$(MAKE) --no-print-directory gate GATE_CACHE=0

# The nightly gate: gate-full, then the checks that left the per-push gate
# because they cost minutes and guard what few commits touch (matz,
# 2026-12-03): scale-test (the analysis's work ratios), incremental-test and
# unit-stability-test (the --incremental / unit builds), gap-check (a gap a
# mode's skip file lists that passes now) and gate-costs (the
# cost report, which judges nothing). A regression they find shows up by the
# next morning instead of at its push. compile-work-test (an application's
# compile work) runs here too, for the counting compiler it shares with
# scale-test; compile-time-test is its coarse half in every gate.
.PHONY: gate-nightly gate-nightly-legs
gate-nightly-legs: scale-test compile-work-test
gate-nightly:
	+@$(MAKE) --no-print-directory gate-full
	+@$(MAKE) --no-print-directory gate-nightly-legs
	@echo "gate-nightly: ALL GREEN"

# gate-rubyspec is listed first so it starts first: it is the leg that ran
# last. Its examples run through xargs, outside the job server, and at the
# default of nproc-2 workers it was still running long after the corpus legs
# had finished, on half the machine. Under the gate it takes every core.
# GATE_RUBYSPEC=0 leaves the rubyspec leg out, for a gate whose rubyspec run
# happens elsewhere at the same commit (the maintainer's merge cycle runs it
# on a second machine beside the CI lanes). A plain `make gate` runs it.
GATE_RUBYSPEC ?= 1
gate-legs: $(if $(filter 0,$(GATE_RUBYSPEC)),,gate-rubyspec) gate-test gate-bench gate-optcarrot gate-rubyboy gate-compile-time gate-pkg-ondemand gate-props gate-method-table gate-mcu-defines
# The corpus leg's C optimization level: -O1 under gcc, -O0 under clang, as
# the CI lanes have it (ci.yml's "Run tests"): gcc's -O1 prunes spinel_rt.h's
# unreferenced statics and compiles faster than its -O0, while clang's -O1
# optimizes every one of them.
GATE_TEST_OPT ?= $(if $(filter 1,$(CC_IS_CLANG)),-O0,-O1)
# The corpus sub-make uses the PCH files of that level. Build them once before
# the leg starts, so the other legs that run beside it never read a PCH it writes.
.PHONY: gate-pch
gate-pch:
	+@$(MAKE) --no-print-directory test-pch OPT=$(GATE_TEST_OPT)
gate-test: gate-pch

# The on-demand packages' tests (PKG_ONDEMAND): what they check is the
# compiler's answers on large Ruby libraries, so the gate runs them. They
# ran in a pre-push clang lane before, which is a portability check and
# not the place for them; rexml was refused on master for a day (#9983)
# while no check ran it (2026-10-23).
# The leg writes into a results directory of its own: gate-test, beside it,
# starts by removing TEST_RESULT_DIR, and when both used it that `rm -rf`
# failed on the files this leg was writing (stopping the corpus leg before
# its first test), or removed this leg's results before it read them.
# The leg removes that directory first, as gate-test does its own: a result
# rule has $(SPINEL) as an order-only prerequisite, so a result left from an
# earlier gate would stand for a new compiler without running.
.PHONY: gate-pkg-ondemand
GATE_PKG_ONDEMAND_DIR = build/test-results-pkg-ondemand
gate-pkg-ondemand: gate-pch
	@rm -rf $(GATE_PKG_ONDEMAND_DIR)
	+@$(MAKE) --no-print-directory pkg-ondemand-test OPT=$(GATE_TEST_OPT) TEST_RESULT_DIR=$(GATE_PKG_ONDEMAND_DIR)

gate-test:
	+@$(MAKE) --no-print-directory test OPT=$(GATE_TEST_OPT) TEST_PLAN_CHECK=--plan-check
	@tools/plan_check.sh --from-results $(TEST_RESULT_DIR)

# The property gates `check` runs. They were in the fast pre-commit target and
# NOT in the pre-push one, so the full gate was not a superset of the quick one
# and a representation regression could pass every leg of it. infer-test caught
# an Int-keyed hash losing its typed variant; nothing else did, for weeks.
# The property tests are independent, so one make runs them side by side
# under the gate's job server (they took 181 s one after another, the
# longest of the gate's legs; spin-check alone is 72 s).
gate-props:
	+@$(MAKE) --no-print-directory alloc-report-test infer-test collect-errors-test spin-check diff-test run-test traits-check-test ty-setter-check node-fields-check route-audit entry-names-check arch-kpi-check frontend-include-check frontend-link-check imemo-shadow-test bop-arity-check-test bop-features-check-test bop-callbacks-test bop-share-check-test poly-cold-test share-strings-test wrap-test process-clock-test process-fork-fail-test
.PHONY: process-clock-test
process-clock-test: $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB)
	@CC="$(CC)" REF_RUBY="$(REF_RUBY)" ruby tools/process_clock_test.rb $(SPINEL)
.PHONY: process-fork-fail-test
process-fork-fail-test: $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB)
	@CC="$(CC)" REF_RUBY="$(REF_RUBY)" ruby tools/process_fork_fail_test.rb $(SPINEL)

# A thread with abort_on_exception whose first turn is the exit drain ends the
# program with its exception, so with status 1, beside a thread that yields
# forever too. The test rule compares those programs' stdout and stderr
# (test/thread_abort_on_exception_exit_drain_no_hook.rb and
# test/thread_abort_on_exception_exit_drain_yielding_no_hook.rb) and accepts
# any status below 129; this checks the status, at the default worker count
# and at SPINEL_WORKERS=1, where main's drain runs every thread itself.
.PHONY: thread-exit-status-test
thread-exit-status-test: $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB) $(SPINEL_TIMEOUT)
	@bin=$$(mktemp "$${TMPDIR:-/tmp}/spinel-thexit.XXXXXX"); ok=1; \
	for t in thread_abort_on_exception_exit_drain_no_hook thread_abort_on_exception_exit_drain_yielding_no_hook; do \
	  $(SPINEL) "test/$$t.rb" -o "$$bin" >/dev/null 2>&1 || { echo "thread-exit-status-test: FAIL ($$t: compile)"; ok=0; continue; }; \
	  for w in "" 1; do \
	    SPINEL_WORKERS=$$w $(TIMEOUT10) "$$bin" >/dev/null 2>&1; rc=$$?; \
	    [ $$rc -eq 1 ] || { echo "thread-exit-status-test: FAIL ($$t at SPINEL_WORKERS=$${w:-default} exited $$rc, expected 1)"; ok=0; }; \
	  done; \
	done; \
	rm -f "$$bin"; \
	if [ $$ok -eq 1 ]; then echo "thread-exit-status-test: pass"; else exit 1; fi
gate-props: thread-exit-status-test

# infer_type's answers kept across queries against fresh ones (#8852): a
# write the setters do not count shows as a differing answer. The whole
# corpus takes minutes (SPINEL_IMEMO=shadow on each program), so this runs a
# sample: the scale programs,
# optcarrot when `make optcarrot` has fetched it, and the programs the
# corpus showed differing with one setter's count taken out. A local's type
# uncounted differs in the first eight, a method's return type in the two
# after them, a node's type in route_object_ivar.rb. In the two after it a yield
# was asked for while another method's sites were being joined, and answered
# under that question. cycle_size_of_object.rb: how a method's calls enter it
# (bp_method) was kept beside the memo, and given again without its owners.
IMEMO_SHADOW_PROGRAMS = test/proc_curry_arity_arg.rb test/issue_3071.rb \
  test/string_receiver_snapshot_copy.rb test/issue_3069.rb test/to_set_forms.rb \
  test/enumerator_produce_pair.rb test/issue_3174.rb test/set_comparator_block.rb \
  test/builtin_singleton_alias_user.rb test/kw_only_positional_hash_sym_local.rb \
  test/route_object_ivar.rb test/new_block_yields_versioned_initialize.rb \
  test/yield_in_replaced_method_reopened_callee.rb test/cycle_size_of_object.rb
imemo-shadow-test: $(SPINEL)
	@SPINEL="$(SPINEL)" sh tools/imemo_shadow_test.sh $(IMEMO_SHADOW_PROGRAMS)
# The same check on every program of test/ (the cident lane runs it before a
# push): tools/imemo_shadow_corpus.sh.
imemo-shadow-corpus: $(SPINEL)
	@SPINEL=$(SPINEL) tools/imemo_shadow_corpus.sh

# The tables infer_type reads are written only through setters that count
# each change for its memo (#8852). Under SP_TY_GUARD their fields are const,
# so a direct write anywhere in the compiler does not compile. The nine
# viewed node arrays also hide their field names outside compiler.h and
# their storage/view owners (compiler.c and codegen_view.c). A pointer that
# drops the const is gcc's -Wdiscarded-qualifiers; clang takes that for an
# unknown option and has the warning under a name of its own.
TY_GUARD_QUAL := -Werror=discarded-qualifiers $(if $(filter 1,$(CC_IS_CLANG)),-Werror=incompatible-pointer-types-discards-qualifiers)
# Monotonic ceilings for #7100 Layer 1 and #11391 architectural KPIs
# (tools/arch_kpi.baseline). Fails if any bypass or legacy metric grows.
arch-kpi-check:
	@ruby tools/arch_kpi_check.rb
	@ruby tools/arch_kpi_check_test.rb >/dev/null

arch-kpi-report:
	@ruby tools/arch_kpi_check.rb --report

# Frontend -> codegen include boundary (#20000): non-codegen sources under src/
# must not include codegen*.h unless tracked in tools/frontend_include.allow.
frontend-include-check:
	@ruby tools/frontend_include_check.rb
	@ruby tools/frontend_include_check_test.rb >/dev/null

# Link-time frontend -> codegen symbol boundary (#20000): Frontend objects must
# not reference external symbols defined in codegen*.o unless tracked in
# tools/frontend_link.allow (catches raw extern prototypes without #include).
FRONTEND_LINK_OBJS = $(filter %.o,$(SPINEL_OBJ) $(SP_PARSE_OBJ) build/csrc/re_lit_check.o $(INLINE_RBS_LIBS) $(PLATFORM_OBJ))
frontend-link-check: $(FRONTEND_LINK_OBJS)
	@NM="$(NM)" ruby tools/frontend_link_check.rb -- $(FRONTEND_LINK_OBJS)
	@CC="$(CC)" NM="$(NM)" ruby tools/frontend_link_check_test.rb >/dev/null

# Every call target lookup goes through call_target (call_plan.c), unless
# tools/route_audit.allow records why the function surveys a name directly.
route-audit:
	@ruby tools/route_audit.rb && echo "route-audit: pass"

# A typed container's store and search entry names come from its row (typed_elem_store_sfx): no src/ line
# formats one by hand or spells a deleted bytes entry, unless tools/entry_names.allow says why it cannot
# name one for a String kind.
entry-names-check:
	@ruby tools/entry_names_check.rb

node-fields-check:
	@ruby tools/node_fields_check.rb

ty-setter-check: $(SPINEL)
	@printf '%s\n' $(patsubst build/csrc/%.o,src/%.c,$(SPINEL_OBJ)) | \
	 xargs -P $(NPROC) -I{} sh -c 'tu=""; case "$$1" in src/codegen*.c) tu="-DSP_CODEGEN_TU";; esac; exec $(CC) $(CFLAGS) -fsyntax-only -DSP_TY_GUARD $$tu $(TY_GUARD_QUAL) -Werror=implicit-function-declaration -Isrc -Ibuild/csrc -I$(PRISM_INC) "$$1"' _ {} && \
	 echo "ty-setter-check: pass"

# The ty_traits table (types.c) against the functions each column names,
# for every builtin kind, in both integer-overflow modes.
# Each builtin-op row with a count range of its own against CRuby's accepted
# counts for its class and name (the arity table, codegen_call.c), the
# Method#arity table against the same counts, and no stale keyword exemption.
bop-arity-check-test: $(SPINEL)
	@$(SPINEL) --check-bop-arity

# A row of a method CRuby has only with a library names that library (CRuby's method tables).
bop-features-check-test: $(SPINEL)
	@$(SPINEL) --check-bop-features

# Committed identity observations; the gate needs no reference CRuby.
build/csrc/builtin_ops-share-check.o: src/builtin_ops.c tools/builtin_share_spec.inc | build/csrc
	$(CC) $(CFLAGS) $(SPINEL_DEPFLAGS) -DSP_BOP_SHARE_CHECK -Isrc -Ibuild/csrc -Itools -c $< -o $@

build/csrc/main-share-check.o: src/main.c build/csrc/spinel_rev.h | build/csrc
	$(CC) $(CFLAGS) $(SPINEL_DEPFLAGS) -DSP_BOP_SHARE_CHECK -Isrc -Ibuild/csrc -c $< -o $@

SHARE_CHECK_OBJ = $(filter-out build/csrc/builtin_ops.o build/csrc/main.o,$(SPINEL_OBJ)) build/csrc/builtin_ops-share-check.o build/csrc/main-share-check.o
build/spinel-share-check: $(SHARE_CHECK_OBJ) $(SP_PARSE_OBJ) build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(INLINE_RBS_LIBS) $(PLATFORM_OBJ)
	$(CC) $(CFLAGS) $^ $(PLATFORM_LIBS) -lm $(LDFLAGS) $(SPINEL_LDFLAGS) -o $@

bop-share-check-test: build/spinel-share-check
	@build/spinel-share-check --check-bop-share

# The callbacks table (src/builtin_callbacks.inc) holds the order and shape
# the lookups assume: sorted rows, a union row per builtin, known roles.
bop-callbacks-test: $(SPINEL)
	@$(SPINEL) --check-bop-callbacks

# The same table against the CRuby it was generated from: regenerates it in
# memory and fails on any drift. It runs every builtin with probe objects, a
# minute or so, so it stays out of the gate. It needs a CRuby 4.0 (any patch
# release); point it at one with `make bop-callbacks-check GATE_RUBY=/path/to/ruby`.
bop-callbacks-check:
	@$(if $(GATE_RUBY),$(GATE_RUBY),ruby) --enable-frozen-string-literal tools/gen_builtin_callbacks.rb --check

SHARE_RUBY ?= ruby
share-spec-check:
	@$(SHARE_RUBY) --enable-frozen-string-literal tools/gen_builtin_share_spec.rb --check

# The arity tables in codegen_call.c against the CRuby they were generated
# from: regenerates them in memory and fails on any drift. It probes for
# most of an hour on a loaded machine (the instance methods' block use is
# the bulk of it), so it stays out of the gate. It needs a CRuby 4.0 with its
# default json and time gems (the generator activates them), any patch
# release; point it at one with `make arity-spec-check ARITY_RUBY=/path/to/ruby`.
ARITY_RUBY ?= ruby
arity-spec-check:
	@$(ARITY_RUBY) tools/gen_builtin_arity_spec.rb --check

# The globals the class facts take for the runtime's (is_runtime_gvar_name)
# against CRuby's own global_variables: any name it lacks is a miss.
runtime-gvar-check: $(SPINEL)
	@SPINEL=$(SPINEL) $(ARITY_RUBY) tools/runtime_gvar_check.rb

# CRuby's own method tables for its builtin classes and modules
# (src/builtin_method_tables.inc) against the CRuby they were generated from:
# regenerates them in memory and fails on any drift. It needs a CRuby 4.0 (any
# patch release) with its default gems; point it at one with
# `make builtin-method-tables-check TABLES_RUBY=/path/to/ruby`. The regen
# target rewrites the file. Both run with RUBYOPT cleared, as the oracle does,
# and take each library at the version CRuby shipped and at the newest installed
# (the tables are the union of the names; the library bits are the shipped
# version's), so a machine with other gems can drift from the
# checked-in file: the check is not part of the gate.
TABLES_RUBY ?= ruby
builtin-method-tables-check:
	@env -u RUBYOPT $(TABLES_RUBY) --enable-frozen-string-literal tools/gen_builtin_method_tables.rb --check
builtin-method-tables-regen:
	@env -u RUBYOPT $(TABLES_RUBY) --enable-frozen-string-literal tools/gen_builtin_method_tables.rb --write

# The value-position iterator (src/value_pos.c) on one method per shape: the
# positions --dump-value-positions lists for test/value-pos/shapes.rb are the
# expected file. test/value_pos_shapes.rb runs the same shapes against CRuby.
# The dump numbers a program node by how many program nodes come before it, so
# a builtin that grows or shrinks leaves the file alone. After a deliberate
# change of the iterator or of tools/value_edges.yml, read the diff, then
# refresh the expected file:
#   spinel --dump-value-positions test/value-pos/shapes.rb > test/value-pos/shapes.expected
# --check-value-pos walks tables built by hand for the limits no program
# reaches: the visit budget and a stack past its 32 entries. A program that is
# an explicit `require "builtins/..."` has that require's load node as its
# final statement (the builtin is a file of its own, not spliced into the
# program): the check asks for that node, a program node the dump numbers
# plainly.
value-pos-test: $(SPINEL)
	@tmp=$$(mktemp -d "$${TMPDIR:-/tmp}/spinel-value-pos.XXXXXX"); \
	printf '%s\n' 'require "builtins/enumerator"' > "$$tmp/builtin.rb"; \
	$(SPINEL) --dump-value-positions "$$tmp/builtin.rb" > "$$tmp/builtin.out" 2>&1; \
	$(SPINEL) --dump-value-positions test/value-pos/shapes.rb > "$$tmp/out" 2>&1; \
	if diff -u test/value-pos/shapes.expected "$$tmp/out" && $(SPINEL) --check-value-pos test/value-pos/shapes.rb && \
	   grep -Eq '^  EXPR #[0-9]+ LoadNode ' "$$tmp/builtin.out"; \
	then echo "value-pos-test: ok"; rm -rf "$$tmp"; \
	else echo "value-pos-test: FAIL"; rm -rf "$$tmp"; exit 1; fi

# Unit self-test of the shared value-origin memoization and DAG walker
# (src/value_origin.c): 1D/2D Pareto dominance, depth-cap re-exploration,
# Tarjan active-cycle non-poisoning, exact sub_height parity, and linear
# diamond scaling.
value-origin-test: $(SPINEL)
	@if $(SPINEL) --check-value-origin test/value-pos/shapes.rb; \
	then echo "value-origin-test: ok"; \
	else echo "value-origin-test: FAIL"; exit 1; fi

# Generated compiler table check/regen pairs. Each generator takes `--check`
# and `--write`; $(3)=1 passes PRISM_CONFIG and requires $(PRISM_DIR)/config.yml
# on `--check`, $(3)=2 passes PRISM_CONFIG without requiring config.yml.
VALUE_EDGES_RUBY ?= ruby
define GEN_TABLE_RULES
.PHONY: $(1)-check $(1)-regen
$(1)-check:
	@if [ "$(3)" = "1" ] && [ ! -f "$$(PRISM_DIR)/config.yml" ]; then \
	  echo "$(1)-check: skipped ($$(PRISM_DIR)/config.yml not found; run 'make deps')"; \
	elif ! command -v $$(VALUE_EDGES_RUBY) >/dev/null 2>&1; then \
	  echo "$(1)-check: skipped (no $$(VALUE_EDGES_RUBY))"; \
	else \
	  $(if $(filter 1 2,$(3)),PRISM_CONFIG="$$(PRISM_DIR)/config.yml" )$$(VALUE_EDGES_RUBY) $(2) --check; \
	fi
$(1)-regen:
	@$(if $(filter 1 2,$(3)),PRISM_CONFIG="$$(PRISM_DIR)/config.yml" )$$(VALUE_EDGES_RUBY) $(2) --write
endef
$(eval $(call GEN_TABLE_RULES,value-edges,tools/gen_value_edges.rb,1))
$(eval $(call GEN_TABLE_RULES,implied-calls,tools/gen_implied_calls.rb,2))
$(eval $(call GEN_TABLE_RULES,node-kinds,tools/gen_node_kinds.rb,1))
$(eval $(call GEN_TABLE_RULES,package-facts,tools/gen_package_facts.rb,0))
$(eval $(call GEN_TABLE_RULES,boot-tables,tools/gen_boot_tables.rb,0))

# nt_implied_calls on one program of every shape the table has a row for: the
# calls --dump-implied-calls prints for test/implied-calls/shapes.rb are the
# expected file. After a deliberate change of tools/implied_calls.yml, read the
# diff, then refresh it:
#   spinel --dump-implied-calls test/implied-calls/shapes.rb > test/implied-calls/shapes.expected
implied-calls-test: $(SPINEL)
	@tmp=$$(mktemp -d "$${TMPDIR:-/tmp}/spinel-implied-calls.XXXXXX"); \
	$(SPINEL) --dump-implied-calls test/implied-calls/shapes.rb > "$$tmp/out" 2>&1; \
	if diff -u test/implied-calls/shapes.expected "$$tmp/out"; \
	then echo "implied-calls-test: ok"; rm -rf "$$tmp"; \
	else echo "implied-calls-test: FAIL"; rm -rf "$$tmp"; exit 1; fi

# Graph mode decides a program's libraries from its parse, before the node
# table exists, so it matches the lowering rows (builtin_names.c) on Prism's
# calls where the desugars match them on the node table (lower_row_nt).
# SPINEL_LOWER_ROWS_CHECK asks both of every call as it is flattened; this
# runs it over the corpus and fails on a disagreement, or when a program
# printed no summary (it stopped before the check ran). Outside the gate.
LOWER_ROWS_PROGS ?= $(wildcard test/*.rb test/share/*.rb test/share/*/*.rb benchmark/*.rb packages/*/test/*.rb)
KWSPLAT_ROWS_PROGS ?= $(shell grep -l -F '**' $(LOWER_ROWS_PROGS))
lower-rows-check: $(SPINEL)
	@printf '%s\n' $(LOWER_ROWS_PROGS) | xargs -P $(NPROC) -n 1 sh -c \
	  'SPINEL_LOWER_ROWS_CHECK=1 $(SPINEL) --dump-ast "$$0" 2>&1 >/dev/null | grep "^lower-rows-check"' | \
	  awk -v want=$(words $(LOWER_ROWS_PROGS)) '/ calls, / { n++; c += $$2; d += $$4; next } { print } \
	       END { printf "lower-rows-check: %d of %d programs, %d calls, %d disagreements\n", n, want, c, d; exit (d > 0 || n != want) }'
# The second leg compiles the programs that write `**` (any operand: a
# variable, a global, `{}`, `nil`; an exponent only adds a program), which
# split_kwsplat_calls turns into two calls: the check runs after the split and
# compares the rows the parse noted for each shape (lr_rows, lr_rows_drop).
# (-S writes the C to stdout, which is dropped: nothing lands in the tree.)
	@printf '%s\n' $(KWSPLAT_ROWS_PROGS) | xargs -P $(NPROC) -n 1 sh -c \
	  'SPINEL_LOWER_ROWS_CHECK=1 $(SPINEL) -S "$$0" 2>&1 >/dev/null | grep "^lower-rows-check"' | \
	  awk -v want=$(words $(KWSPLAT_ROWS_PROGS)) '/ calls, / { n++; c += $$2; d += $$4; next } { print } \
	       END { printf "lower-rows-check (after the split): %d of %d programs, %d calls, %d disagreements\n", n, want, c, d; exit (d > 0 || n != want) }'

# lib/sp_poly_cold.c holds functions spinel_rt.h used to define static in every
# generated unit. Compiled once, its object must not depend on the integer
# overflow mode and must not reach a writable static of its own (a private copy
# of a hook the generated unit sets stays NULL, and the optimizer folds the test
# away); tools/poly_cold_check.rb states both and checks them. It reads the
# object with objdump and readelf, which are ELF tools: on a host whose objects
# are not ELF (macOS's Mach-O, Windows' PE) the leg is skipped rather than failed.
poly-cold-test:
	@case "$$(uname -s)" in \
	  Darwin|CYGWIN*|MINGW*|MSYS*) echo "poly-cold-test: skipped (needs an ELF host: objdump and readelf)" ;; \
	  *) ruby tools/poly_cold_check.rb $(CC) ;; \
	esac

traits-check-test: $(SPINEL)
	@$(SPINEL) --check-traits -c test/box_random_argf.rb -o /dev/null && \
	 $(SPINEL) --check-traits --int-overflow=promote -c test/box_random_argf.rb -o /dev/null

# Front-end and backend scaling suite (tools/scale_test.sh). Measures
# deterministic compiler work counts with build/spinel-work at N and 2N/4N.
# Export any *_LIMIT or SCALE_JOBS overrides set in config.mk / local.mk so
# env, CLI, and file overrides all reach tools/scale_test.sh.
$(foreach v,$(filter %_LIMIT SCALE_JOBS,$(.VARIABLES)),$(if $(filter file override,$(origin $(v))),$(eval export $(v))))
scale-test: $(SPINEL_WORK) $(filter packages/ffi/sp_ffi.o,$(BUNDLED_NATIVE_OBJS))
	@SPINEL_WORK="$(SPINEL_WORK)" SPINEL_WORK_RUN="$(SPINEL_WORK_RUN)" \
	  RBS_INC="$(RBS_INC)" SPINEL_INT_BITS="$(SPINEL_INT_BITS)" \
	  sh tools/scale_test.sh

.PHONY: bisect-test
# `spinel bisect`, end to end. The search has its own corpus test
# (test/tools_bisect_search.rb); this leg is the plumbing around it: the
# dispatch from `spinel bisect`, the builds under an allow-list, the oracles,
# the exit status for each answer, and the scratch cleanup. No program in the
# tree is miscompiled, so the wrong answers are staged: an oracle command
# that calls a build wrong when chosen keys of a real log are allowed
# (test/fixtures/bisect/oracle.sh), and a stand-in compiler whose binaries
# print which way one decision went (fake_spinel.sh). One of the gate's
# property tests: gate-props waits for it.
# The run-time cost checks of #7501 (matz, 2026-10-13: items 1, 2 and 4 in
# the gate). run-scale-test fails past a shape's limit; gate-costs reports
# the representation and C cost changes against the base and does not fail
# on them (a cost is explained in the pull request). gate-costs runs in
# gate-nightly, not in every gate: it judges nothing and took about seven
# minutes of each one (matz, 2026-12-03).
gate-props: run-scale-test c-scale-test
gate-nightly-legs: gate-costs
gate-costs: $(SPINEL)
	@tools/gate_costs.sh

# The generated C must not depend on the line map: a sample of the corpus
# (every tenth program, the test/share programs and the --rbs one whose
# handle once did not fit its buffer, #9115) compiled with and without
# --no-line-map in both builds, compared with the line map taken out
# (tools/line_map_check.sh). The corpus C diffs compile with --no-line-map
# and cannot see such codegen. Two programs are also compiled from a
# directory whose name holds the words the passes over the finished C look
# for (a setjmp, a loop, a root): the directives carry the file's path, and
# those passes read the code alone.
# The sample is listed by the recipe's shell: expanded by make, it and
# test/share made the recipe a single argument past the kernel's 128 KB.
LINE_MAP_SAMPLE_SH = $$($(call rb_files,test) | awk 'NR % 10 == 0') test/setjmp_local_volatile.rb test/hcv_text_size_line_map.rb
ifeq ($(wildcard $(RBS_INC)/rbs/parser.h),)
LINE_MAP_RBS =
else
LINE_MAP_RBS = rbs-seed-extractor
endif
gate-props: line-map-check

# An edit to one method changes that method's C alone (tools/unit_stability.sh):
# the scale program's middle unit is edited three ways and the differing
# lines of C are counted against a bound, so a name numbered across the
# whole program (a temp, a proc function, a literal, a node) cannot come
# back unnoticed and spread one edit's difference over the whole file.
unit-stability-test: $(SPINEL)
	@tools/unit_stability.sh $(SPINEL)
gate-nightly-legs: unit-stability-test

# --exceptions=abort on the host (docs/baremetal-exceptions.md): a raise
# prints `Class: message` after the program's own output and traps, with no
# at_exit hook; a -g build gives the full report and runs the hook; rescue
# is refused naming the flag.
exceptions-abort-test: $(SPINEL) $(SP_RT_NOEXC_LIB) $(SP_RT_NOEXC_REPORT_LIB)
	@SPINEL="$(SPINEL)" sh tools/exceptions_abort_test.sh
gate-props: exceptions-abort-test

# An --incremental build links the binary a from-scratch build gives, and a
# local edit recompiles a bounded number of units (tools/incremental_test.sh):
# warm builds of the scale program's edits against SPINEL_NO_CACHE=1 builds,
# the refused flags, a unit directory's shape, a planted missing declaration,
# a corpus smoke, two builds on one cache and the prune. The archives are
# prerequisites because every check links, threaded programs included.
incremental-test: $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB)
	@tools/incremental_test.sh $(SPINEL)
gate-nightly-legs: incremental-test

# Wall times, units and misses of the plain, --jobs and --incremental builds
# of the scale program, cold, warm after each edit and as a no-op, at two unit
# sizes, as a Markdown table (tools/incremental_bench.sh). The scale program
# has K=100 and K=400 units unless INCREMENTAL_BENCH_K lists others. Minutes
# long, so not a gate leg.
incremental-bench: $(SPINEL) $(SP_RT_LIB)
	@tools/incremental_bench.sh $(foreach k,$(INCREMENTAL_BENCH_K),-k $(k)) $(SPINEL)

line-map-check: $(SPINEL) $(LINE_MAP_RBS)
	@ok=1; \
	tools/line_map_check.sh -j $(NPROC) $(LINE_MAP_SAMPLE_SH) || ok=0; \
	tools/line_map_check.sh -j $(NPROC) $(LINE_MAP_SAMPLE_SH) test/share/*.rb || ok=0; \
	if [ -n "$(LINE_MAP_RBS)" ]; then \
	  tools/line_map_check.sh -j $(NPROC) --rbs test/rbs-seed/sig test/rbs-seed/shared_rbs_split_tail.rb || ok=0; \
	else echo "line-map-check: --rbs skipped (vendor/rbs not fetched; run 'make deps')"; fi; \
	d=$$(mktemp -d "$${TMPDIR:-/tmp}/spinel-line-map.XXXXXX") || exit 2; \
	w="$$d/setjmp goto for (while (do {SP_GC_ROOT sp_gc_nroots"; mkdir -p "$$w"; \
	cp test/gc_root_elided_array_slot.rb test/setjmp_local_volatile.rb test/each_return_value.rb "$$w/"; \
	tools/line_map_check.sh "$$w"/*.rb || ok=0; \
	rm -rf "$${d:?}"; \
	[ $$ok -eq 1 ]

.PHONY: doctor-test
gate-props: doctor-test
doctor-test: $(SPINEL) bin/spinel-doctor
	@set -e; \
	d=$$(mktemp -d "$${TMPDIR:-/tmp}/spinel-doctor.XXXXXX"); trap 'rm -rf "$$d"' EXIT; \
	tmp="$$d/doctor's files"; mkdir "$$tmp"; \
	printf 'a = [1, "a"][0]\np a + 2\n' > "$$tmp/a b.rb"; \
	TMPDIR="$$tmp" SPINEL="$(SPINEL)" bin/spinel-doctor --only build,behavior,advice "$$tmp/a b.rb" -- -I "$$tmp" > "$$d/report" || \
	  { cat "$$d/report"; exit 1; }; \
	grep -Fq "$$tmp/a b.rb:2:" "$$d/report"; \
	grep -Fq '[ok]   build' "$$d/report"; \
	if command -v ruby >/dev/null 2>&1; then grep -Fq '[ok]   behavior' "$$d/report"; fi; \
	echo "doctor-test: pass"

gate-props: bisect-test
bisect-test: $(SPINEL) bin/spinel-bisect
	@SPINEL_BIN="$(SPINEL)" sh tools/bisect_test.sh

.PHONY: reduce-test
gate-props: reduce-test
reduce-test: $(SPINEL) bin/spinel-reduce
	@set -e; \
	d=$$(mktemp -d "$${TMPDIR:-/tmp}/spinel-reduce.XXXXXX"); trap 'rm -rf "$$d"' EXIT; \
	tmp="$$d/reducer's files"; mkdir "$$tmp"; \
	printf 'puts 42\n' > "$$d/input.rb"; \
	rc=0; TMPDIR="$$tmp" SPINEL="$(SPINEL)" bin/spinel-reduce "$$d/input.rb" > "$$d/log" 2>&1 || rc=$$?; \
	[ $$rc -eq 1 ] && grep -q 'nothing to reduce' "$$d/log" || { cat "$$d/log"; exit 1; }; \
	echo "reduce-test: pass"

# `spinel diff`, end to end, on the answers the tool has to give: a
# program both runtimes agree on (exit 0), a documented divergence (exit 1,
# exception-diff), a refusal (exit 2, compile-error), and a confirmation run
# that crashes (exit 3) or times out (exit 1). The normalization
# and the classifier have their own corpus tests (test/tools_diff_*.rb);
# this leg is the plumbing: the dispatch from `spinel diff`, the two runs,
# the report, and the scratch cleanup.
diff-test: $(SPINEL) bin/spinel-diff
	@SPINEL_BIN="$(SPINEL)" sh tools/diff_test.sh
# `spinel run` and `spinel irb` start the interpreter beside the compiler
# (src/main.c, exec_interpreter). The gate does not build the interpreter,
# so a copy of the compiler in a directory of its own gets a script in the
# place of the interpreter: the script gets the arguments untouched, and
# its status is the answer. With nothing in that place, one line names
# `make fluxpinel` and the status is 4.
.PHONY: run-test
run-test: $(SPINEL)
	@SPINEL="$(SPINEL)" sh tools/run_test.sh
gate-bench: bench
gate-optcarrot: optcarrot
gate-rubyboy: rubyboy
.PHONY: gate-compile-time
gate-compile-time: compile-time-test
.PHONY: gate-rubyspec
gate-rubyspec:
	+@$(MAKE) --no-print-directory rubyspec-gate RUBYSPEC_JOBS=$(or $(RUBYSPEC_JOBS),$(NPROC))
# The method-table check (tools/method_table_check.sh): a family #10866 has
# moved onto call_target (FAIL_FAMILIES) has no read of the tables left
# outside it, and no program fails only under --method-table-check. Without
# it in the gate a merge reopened the super family unseen. Like the rubyspec
# leg its compiles run through xargs, outside the job server, on every core
# (METHOD_TABLE_CHECK_JOBS), each under the time limit, so a compile that
# loops fails the leg instead of hanging the gate. It reads
# build/optcarrot-single.rb, which the optcarrot leg writes, so it runs after
# that leg. The result cache does not cover it: what it checks is spinel's
# own run, the step the cache never skips.
.PHONY: gate-method-table
gate-method-table: gate-optcarrot | $(SPINEL_TIMEOUT)
	@METHOD_TABLE_CHECK_JOBS=$(or $(METHOD_TABLE_CHECK_JOBS),$(NPROC)) METHOD_TABLE_CHECK_TIMEOUT=$(SPINEL_TIMEOUT) \
	  tools/method_table_check.sh -q

# The runtime under the bare-metal MCU defines, SP_NO_SLAB and SP_NO_GC_PHASES:
# no other leg builds it, so a slab entry point added without its stand-in in
# lib/sp_gc.h would first fail on a device. tools/mcu_defines_check.sh compiles
# every RT_MEMBERS file with both, links a small program against them and
# compares its output with CRuby's, plain and under GC stress. The result
# cache does not cover it.
.PHONY: mcu-defines-check gate-mcu-defines
mcu-defines-check: $(SPINEL) $(RE_OBJ) $(PLATFORM_OBJ) lib/spinel_rt_responds_generated.h
	@tools/mcu_defines_check.sh "$(SPINEL)" "$(CC)" "$(COPT)" "$(NPROC)" "$(RE_OBJ)" "$(PLATFORM_OBJ)" \
	  "$(PLATFORM_LIBS) $(if $(filter Linux,$(HOST_UNAME)),-lcrypt)" "$(RT_MEMBERS)"
gate-mcu-defines: mcu-defines-check

# A Float as a C float, SP_USE_FLOAT32 (lib/sp_types.h), for a target whose
# FPU has single precision only. tools/float32_check.sh compiles every
# RT_MEMBERS file with it and runs test/float32/*.rb against them, each
# compared with its .expected (the single-precision answers). The result
# cache does not cover it. Not a gate leg, as newlib-test is not.
.PHONY: float32-check
float32-check: $(SPINEL) $(RE_OBJ) $(PLATFORM_OBJ) lib/spinel_rt_responds_generated.h
	@tools/float32_check.sh "$(SPINEL)" "$(CC)" "$(COPT)" "$(NPROC)" "$(RE_OBJ)" "$(PLATFORM_OBJ)" \
	  "$(PLATFORM_LIBS) $(if $(filter Linux,$(HOST_UNAME)),-lcrypt)" "$(RT_MEMBERS)"
