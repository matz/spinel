# ---- ruby/spec coverage harness (tools/rubyspec/) ----
.PHONY: optcarrot rubyboy rubyspec rubyspec-gate
# Measures CRuby-compatibility coverage: extracts ruby/spec into one program
# per example, classifies each as PASS/FAIL/REJECT/ERROR against spinel, and
# ranks the reject diagnostics -- the "what to implement next" list. Not part
# of the gate (it measures the frontier, it does not defend it).
RUBYSPEC_DIR := build/rubyspec
# Pinned ruby/spec revision: the expectations manifest is only meaningful
# against this exact tree. Bumping it is a deliberate act: re-run the full
# measurement, review the manifest diff, and commit both together.
RUBYSPEC_REV := 79e2dee

$(RUBYSPEC_DIR)/.pinned:
	@if [ ! -d $(RUBYSPEC_DIR) ]; then \
	  git clone https://github.com/ruby/spec $(RUBYSPEC_DIR); \
	fi
	@git -C $(RUBYSPEC_DIR) rev-parse -q --verify $(RUBYSPEC_REV) >/dev/null 2>&1 || \
	  git -C $(RUBYSPEC_DIR) fetch -q origin
	@git -C $(RUBYSPEC_DIR) checkout -q $(RUBYSPEC_REV)
	@touch $@

# Opted-in spec suites: each <dir> maps to expectations/<dir with / -> ->.tsv.
# Add a directory here + generate its manifest (gen_manifest.rb) to enroll it.
# (core/comparable is not enrolled: its specs build fixture classes through
# Module.new/def_method patterns the extractor can't project -- 53 of 54
# extract as HARNESS-SKEW, leaving nothing to defend.)
RUBYSPEC_SUITES := language core/array core/string core/hash core/integer core/range core/symbol core/float core/matchdata core/set core/math core/rational core/nil core/true core/false core/time core/proc core/regexp core/exception core/struct core/complex core/random

# The driver's default PCH is for -O2, and --debug's -O0 includes -g.
# Precompile once for the level run.sh will pass, after .written has
# cleared the old headers. A failed PCH still leaves the textual build.
ifeq ($(words $(RUBYSPEC_OPT)),1)
ifneq ($(filter -O0 -O1 -O3 -Og -Os,$(RUBYSPEC_OPT)),)
export RUBYSPEC_OPT
rubyspec rubyspec-gate: | lib/pch/.rubyspec$(RUBYSPEC_OPT)
lib/pch/.rubyspec$(RUBYSPEC_OPT): lib/pch/.written
	@if test -f $< && $(SPINEL) --write-pch $(RUBYSPEC_OPT) -e ''; then touch $@; fi
endif
endif

rubyspec: $(SPINEL) $(RUBYSPEC_DIR)/.pinned | $(SPINEL_TIMEOUT)
	@for d in $(RUBYSPEC_SUITES); do \
	  nm=$$(echo $$d | tr / -); \
	  echo "=== ruby/spec $$d ==="; \
	  rm -rf build/rubyspec-ex-$$nm && ruby tools/rubyspec/extract.rb $(RUBYSPEC_DIR)/$$d build/rubyspec-ex-$$nm || exit 1; \
	  REF_RUBY="$(REF_RUBY)" bash tools/rubyspec/run.sh build/rubyspec-ex-$$nm build/rubyspec-results-$$nm.tsv; \
	  ruby tools/rubyspec/manifest_diff.rb tools/rubyspec/expectations/$$nm.tsv build/rubyspec-results-$$nm.tsv || true; \
	done

# Retention gate: re-run only the examples the manifests expect to PASS and
# fail on any regression. Improvements (non-PASS -> PASS) never fail this
# target -- they surface in `make rubyspec`'s manifest diff instead, and are
# promoted by regenerating the manifest deliberately.
# A failed extraction or run fails the suite, as does a results file with fewer
# rows than the list: an example that never ran is not one that still passes.
# Unchecked, an extractor crash left most examples unextracted, run.sh bailed
# out, and the missing results file counted as zero regressions.
#
# RUBYSPEC_SHARD=k/n: keep only every n-th expected-PASS example per suite
# (0-indexed offset k-1), so a CI fork can split the slowest suite (language)
# across parallel jobs while every shard still runs its own "every listed
# example ran" and "no regression" check. Running k=1..n covers the full
# list exactly once, so the shards' combined result is the same gate the
# unsharded target runs. Unset (the default), the whole list runs, byte-for-byte
# as before.
rubyspec-gate: $(SPINEL) $(RUBYSPEC_DIR)/.pinned | $(SPINEL_TIMEOUT) $(if $(filter 0,$(GATE_CACHE)),,$(RESULT_KEY))
	@ok=1; for d in $(RUBYSPEC_SUITES); do \
	  nm=$$(echo $$d | tr / -); \
	  rm -rf build/rubyspec-ex-$$nm build/rubyspec-gate-$$nm.tsv; \
	  if ! ruby tools/rubyspec/extract.rb $(RUBYSPEC_DIR)/$$d build/rubyspec-ex-$$nm; then \
	    echo "rubyspec-gate[$$d]: extraction failed"; ok=0; continue; \
	  fi; \
	  awk -F'\t' '$$2=="PASS"{print $$1}' tools/rubyspec/expectations/$$nm.tsv > build/rubyspec-gate-$$nm.list; \
	  if [ -n "$(RUBYSPEC_SHARD)" ]; then \
	    case "$(RUBYSPEC_SHARD)" in \
	      [1-9]*/[1-9]*) ;; \
	      *) echo "rubyspec-gate: RUBYSPEC_SHARD must be k/n with positive integers, got '$(RUBYSPEC_SHARD)'" >&2; exit 1;; \
	    esac; \
	    k=$$(echo $(RUBYSPEC_SHARD) | cut -d/ -f1); n=$$(echo $(RUBYSPEC_SHARD) | cut -d/ -f2); \
	    case "$$k" in *[!0-9]*) echo "rubyspec-gate: RUBYSPEC_SHARD's k must be a plain integer, got '$$k'" >&2; exit 1;; esac; \
	    case "$$n" in *[!0-9]*) echo "rubyspec-gate: RUBYSPEC_SHARD's n must be a plain integer, got '$$n'" >&2; exit 1;; esac; \
	    if [ "$$k" -lt 1 ] || [ "$$n" -lt 1 ] || [ "$$k" -gt "$$n" ]; then \
	      echo "rubyspec-gate: RUBYSPEC_SHARD=$$k/$$n must have 1 <= k <= n" >&2; exit 1; \
	    fi; \
	    awk -v k="$$k" -v n="$$n" '(NR-1)%n==k-1' build/rubyspec-gate-$$nm.list > build/rubyspec-gate-$$nm.list.shard; \
	    mv build/rubyspec-gate-$$nm.list.shard build/rubyspec-gate-$$nm.list; \
	  fi; \
	  if ! RUBYSPEC_ONLY=build/rubyspec-gate-$$nm.list RUBYSPEC_GATE=1 RUBYSPEC_RESULT_KEY="$(RESULT_KEY)" \
	    REF_RUBY="$(REF_RUBY)" bash tools/rubyspec/run.sh build/rubyspec-ex-$$nm build/rubyspec-gate-$$nm.tsv >/dev/null; then \
	    echo "rubyspec-gate[$$d]: run.sh failed"; ok=0; continue; \
	  fi; \
	  want=$$(wc -l < build/rubyspec-gate-$$nm.list); \
	  ran=$$(wc -l < build/rubyspec-gate-$$nm.tsv); \
	  bad=$$(awk -F'\t' '$$2!="PASS"' build/rubyspec-gate-$$nm.tsv | wc -l); \
	  if [ $$ran -ne $$want ]; then \
	    echo "rubyspec-gate[$$d]: ran $$ran of $$want expected-PASS examples"; ok=0; \
	  elif [ $$bad -ne 0 ]; then \
	    echo "rubyspec-gate[$$d]: $$bad regression(s):"; \
	    awk -F'\t' '$$2!="PASS"' build/rubyspec-gate-$$nm.tsv; ok=0; \
	  else \
	    echo "rubyspec-gate[$$d]: all $$(wc -l < build/rubyspec-gate-$$nm.list) expected-PASS examples still pass"; \
	  fi; \
	done; [ $$ok -eq 1 ]

# ---- Optcarrot integration test ----
# Forcing the small leaf methods inline is the default now; keep the knob so a
# before-and-after can measure the plain build, which is what an inference
# change wants when the question is whether the emitted code changed rather
# than how the inliner reacted: `make optcarrot OPTCARROT_FLAGS=--no-inline-hot`.
# The Integer overflow mode is wrap unless OPTCARROT_INT_OVERFLOW names another
# (raise, wrap or promote): `make optcarrot OPTCARROT_INT_OVERFLOW=raise`.
# spinel emits the C for it and the separate cc step gets the matching define
# (docs/int-overflow.md).
OPTCARROT_FLAGS ?=
OPTCARROT_INT_OVERFLOW ?= wrap
OPTCARROT_INT_OVERFLOW_DEFINE = $(if $(filter raise,$(OPTCARROT_INT_OVERFLOW)),RAISE,$(if $(filter wrap,$(OPTCARROT_INT_OVERFLOW)),WRAP,$(if $(filter promote,$(OPTCARROT_INT_OVERFLOW)),PROMOTE)))
OPTCARROT_DIR  := build/optcarrot
OPTCARROT_REPO := https://github.com/mame/optcarrot.git
OPTCARROT_BRANCH := experiment/spinel

# Shallow-clone a pinned branch or tag when its build directory is absent.
GIT_CLONE_SHALLOW = if [ ! -d $(1) ]; then git clone --depth=1 --branch=$(2) $(3) $(1); fi

optcarrot: $(SPINEL) $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@if [ -z "$(OPTCARROT_INT_OVERFLOW_DEFINE)" ]; then \
	  echo "optcarrot: OPTCARROT_INT_OVERFLOW must be raise, wrap or promote, not '$(OPTCARROT_INT_OVERFLOW)'" >&2; exit 1; \
	fi
	@$(call GIT_CLONE_SHALLOW,$(OPTCARROT_DIR),$(OPTCARROT_BRANCH),$(OPTCARROT_REPO))
	@ruby $(OPTCARROT_DIR)/tools/pack-for-spinel.rb > build/optcarrot-single.rb
	@$(SPINEL) $(OPTCARROT_FLAGS) --int-overflow=$(OPTCARROT_INT_OVERFLOW) build/optcarrot-single.rb -c --no-line-map -o build/optcarrot-single.c
	@$(CC) $(CFLAGS) -DSP_INT_OVERFLOW_MODE_$(OPTCARROT_INT_OVERFLOW_DEFINE) -Ilib build/optcarrot-single.c $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm $(GC_FLAGS) -o build/optcarrot-single
	@n=$${OPTCARROT_RUNS:-5}; fps=""; out=""; \
	for i in $$(seq 1 $$n); do \
	  out=$$($(TIMEOUT60) ./build/optcarrot-single 2>&1); \
	  f=$$(echo "$$out" | sed -n 's/^fps: \([0-9.]*\)$$/\1/p'); \
	  [ -n "$$f" ] && fps="$$fps $$f"; \
	done; \
	echo "$$out" | grep -v '^fps:'; \
	echo "$$fps" | tr ' ' '\n' | grep -v '^$$' | sort -g | \
	  awk -v n="$$n" '{v[NR]=$$1} END { \
	    if (NR==0) exit; \
	    m=(NR%2)?v[(NR+1)/2]:(v[NR/2]+v[NR/2+1])/2; \
	    printf "fps: %.1f  (median of %d; %.1f-%.1f, spread %.1f%%)\n", m, NR, v[1], v[NR], (v[NR]-v[1])/m*100 }'; \
	if echo "$$out" | grep -q "^checksum: 59662$$" && [ -n "$$fps" ]; then \
	  echo "Optcarrot: OK"; \
	else \
	  echo "Optcarrot: FAIL -- expected 'fps: <num>' and 'checksum: 59662'"; \
	  exit 1; \
	fi

# ---- Rubyboy integration test ----
# Rubyboy is a Game Boy emulator. Its headless benchmark prints the checksum of
# the final frame, which CRuby prints too for the same number of frames.
RUBYBOY_DIR  := build/rubyboy
RUBYBOY_REPO := https://github.com/sacckey/rubyboy.git
RUBYBOY_TAG  := v1.7.1
RUBYBOY_CHECKSUM := 661048662

rubyboy: $(SPINEL) $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@$(call GIT_CLONE_SHALLOW,$(RUBYBOY_DIR),$(RUBYBOY_TAG),$(RUBYBOY_REPO))
	@$(SPINEL) -I $(RUBYBOY_DIR)/lib $(RUBYBOY_DIR)/exe/rubyboy-bench -o build/rubyboy-bench
	@out=$$($(TIMEOUT60) ./build/rubyboy-bench --frames 600 --count 3 2>&1); \
	echo "$$out"; \
	if echo "$$out" | grep -q "^Checksum: $(RUBYBOY_CHECKSUM)$$"; then \
	  echo "Rubyboy: OK"; \
	else \
	  echo "Rubyboy: FAIL -- expected 'Checksum: $(RUBYBOY_CHECKSUM)'"; \
	  exit 1; \
	fi

# ---- Compile time of an application ----
# CyberTrain's blog generator and the synthetic programs of
# test/scale/held_code_asks.sh and test/scale/class_object_path.sh, compiled
# to C. 1c6580ec0 took the generator from seconds to minutes with every leg
# of the gate green, and the work of optcarrot and rubyboy did not move.
# held_code_asks holds that one shape, and class_object_path the one #19424
# took from seconds to minutes, which the generator does not have. The
# generator is here for the next one, as ordinary application code (a web
# framework's code generator): 17300 lines in 52 files, 815 defs, 926 blocks
# and 273 attr names, which its blocks call 622 times.
# Optcarrot and rubyboy, two emulators, call none of theirs in a block.
#
# compile-time-test, in every gate, runs the compiler the gate has built
# already, each compile under a limit of CPU seconds, which a busy machine
# stretches far less than the clock. The limit is several times what a
# compile takes: it stops a blow-up, not a drift. compile-work-test, in the
# nightly gate, is for the drift: it counts the generator's work with the
# counting compiler (scale-test's), the same on every run but for a few
# units. Building that compiler takes minutes of CPU, so it is not in every
# gate. A change with a reason to cost more raises CYBERTRAIN_WORK_LIMIT and
# says why.
CYBERTRAIN_DIR  := build/cybertrain
CYBERTRAIN_REPO := https://github.com/saeki-mototsune/CyberTrain.git
CYBERTRAIN_REV  := caaa64664cad11dfc388ce71ab65ccb2f5b17b86
CYBERTRAIN_GEN  := -I $(CYBERTRAIN_DIR) $(CYBERTRAIN_DIR)/examples/blog/bin/gen.rb
COMPILE_CPU_LIMIT ?= 30
COMPILE_HELD_CODE_N ?= 400
# (2 CPU seconds; 109 with #19424's walk)
COMPILE_CLASS_OBJECT_PATH_N ?= 1400
# (1312.2M units at 2026-12-15, and about half as many again)
CYBERTRAIN_WORK_LIMIT ?= 2000000000

.PHONY: cybertrain-src compile-time-test compile-work-test
cybertrain-src:
	@sh tools/compile_time_check.sh fetch $(CYBERTRAIN_DIR) $(CYBERTRAIN_REPO) $(CYBERTRAIN_REV)
compile-time-test: $(SPINEL) cybertrain-src
	@mkdir -p build/compile-time
	@sh test/scale/held_code_asks.sh $(COMPILE_HELD_CODE_N) > build/compile-time/held_code_asks.rb
	@sh tools/compile_time_check.sh time $(COMPILE_CPU_LIMIT) "held_code_asks N=$(COMPILE_HELD_CODE_N)" $(SPINEL) build/compile-time/held_code_asks.rb
	@sh test/scale/class_object_path.sh $(COMPILE_CLASS_OBJECT_PATH_N) > build/compile-time/class_object_path.rb
	@sh tools/compile_time_check.sh time $(COMPILE_CPU_LIMIT) "class_object_path N=$(COMPILE_CLASS_OBJECT_PATH_N)" $(SPINEL) build/compile-time/class_object_path.rb
	@sh tools/compile_time_check.sh time $(COMPILE_CPU_LIMIT) "CyberTrain's blog generator" $(SPINEL) $(CYBERTRAIN_GEN)
	@echo "compile-time-test: pass"
# (a longer CPU limit, which only ends a run the count would fail anyway)
compile-work-test: $(SPINEL_WORK) cybertrain-src
	@sh tools/compile_time_check.sh work $(CYBERTRAIN_WORK_LIMIT) 600 "CyberTrain's blog generator" $(SPINEL_WORK_RUN) $(CYBERTRAIN_GEN)
	@echo "compile-work-test: pass"
