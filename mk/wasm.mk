# ---- wasm32-wasi runtime archive ----
# `spinel --target=wasm32-wasi` links lib/wasm32-wasi/libspinel_rt.a, the
# same sources compiled by the wasi-sdk's clang (WASI_SDK, or the sdk's own
# WASI_SDK_PATH, else /opt/wasi-sdk) with lib/wasi's stand-ins for the POSIX
# headers wasi-libc leaves out and the flags the driver passes the program
# (src/main.c: the same list, so the two halves of one module agree).
# Single-threaded only: wasm has no threads without SharedArrayBuffer. The
# bundled packages get a `<stem>_wasi.o` each, which the driver links in
# place of the native object; openssl is glue over a system libssl and has
# none. Not built by default: `make wasm-rt` on demand, and only where the
# sdk is.
WASI_SDK ?= $(if $(WASI_SDK_PATH),$(WASI_SDK_PATH),/opt/wasi-sdk)
WASI_CC = $(WASI_SDK)/bin/clang
WASI_AR = $(WASI_SDK)/bin/llvm-ar
WASI_CFLAGS = -Ilib/wasi -D_WASI_EMULATED_SIGNAL -D_WASI_EMULATED_PROCESS_CLOCKS -D_WASI_EMULATED_GETPID -D_WASI_EMULATED_MMAN \
              -mllvm -wasm-enable-sjlj -mllvm -wasm-use-legacy-eh=false
SP_RT_WASI_LIB = lib/wasm32-wasi/libspinel_rt.a
WASI_SHIM_HDRS = $(wildcard lib/wasi/*.h lib/wasi/sys/*.h)

build/wasm32-wasi/regexp/%.o: lib/regexp/%.c $(RE_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) $(CROSS_SEC_FLAGS) $(RE_CASE_FLAGS) $(WASI_CFLAGS) -Ilib/regexp -Ilib/regexp/shim $< -o $@

build/wasm32-wasi/wasi/%.o: lib/wasi/%.c $(WASI_SHIM_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) -Wno-all $(CROSS_SEC_FLAGS) $(WASI_CFLAGS) -Ilib $< -o $@

build/wasm32-wasi/%.o: lib/%.c $(RT_HDRS) $(WASI_SHIM_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) -Wno-all $(CROSS_SEC_FLAGS) $(WASI_CFLAGS) -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@

RE_WASI_OBJ = $(patsubst lib/regexp/%.c,build/wasm32-wasi/regexp/%.o,$(RE_SRC))
WASI_SHIM_OBJ = $(patsubst lib/wasi/%.c,build/wasm32-wasi/wasi/%.o,$(wildcard lib/wasi/*.c))

$(SP_RT_WASI_LIB): $(RE_WASI_OBJ) $(WASI_SHIM_OBJ) $(addprefix build/wasm32-wasi/,$(addsuffix .o,$(RT_MEMBERS)))
	@mkdir -p $(@D)
	rm -f $@ && $(WASI_AR) rcs $@ $^

BUNDLED_NATIVE_WASI_OBJS = $(patsubst %.o,%_wasi.o,$(filter-out packages/openssl/% packages/ffi/% packages/pty/%,$(BUNDLED_NATIVE_OBJS)))
packages/%_wasi.o: packages/%.c lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h $(WASI_SHIM_HDRS)
	$(WASI_CC) -c $(COPT) -Wno-all $(CROSS_SEC_FLAGS) $(WASI_CFLAGS) -Ilib -I$(@D) $< -o $@

# --exceptions=abort (#8401): the same archive with no setjmp/longjmp, for a
# host without the exception-handling proposal -- no sjlj lowering, and the
# runtime's abort form of the pair (lib/sp_setjmp.h, SP_EXC_ABORT).
WASI_NOEXC_CFLAGS = $(filter-out -mllvm -wasm-enable-sjlj -wasm-use-legacy-eh=false,$(WASI_CFLAGS)) -DSP_EXC_ABORT
SP_RT_WASI_NOEXC_LIB = lib/wasm32-wasi/libspinel_rt_noexc.a

build/wasm32-wasi-noexc/regexp/%.o: lib/regexp/%.c $(RE_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) $(CROSS_SEC_FLAGS) $(RE_CASE_FLAGS) $(WASI_NOEXC_CFLAGS) -Ilib/regexp -Ilib/regexp/shim $< -o $@

build/wasm32-wasi-noexc/wasi/%.o: lib/wasi/%.c $(WASI_SHIM_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) -Wno-all $(CROSS_SEC_FLAGS) $(WASI_NOEXC_CFLAGS) -Ilib $< -o $@

build/wasm32-wasi-noexc/%.o: lib/%.c $(RT_HDRS) $(WASI_SHIM_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) -Wno-all $(CROSS_SEC_FLAGS) $(WASI_NOEXC_CFLAGS) -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@

$(SP_RT_WASI_NOEXC_LIB): $(patsubst lib/regexp/%.c,build/wasm32-wasi-noexc/regexp/%.o,$(RE_SRC)) \
                         $(patsubst lib/wasi/%.c,build/wasm32-wasi-noexc/wasi/%.o,$(wildcard lib/wasi/*.c)) \
                         $(addprefix build/wasm32-wasi-noexc/,$(addsuffix .o,$(RT_MEMBERS)))
	@mkdir -p $(@D)
	rm -f $@ && $(WASI_AR) rcs $@ $^

# The same with the full uncaught report (-DSP_EXC_ABORT_REPORT), linked for
# a --debug or -g build, as the host's libspinel_rt_noexc_report.a.
WASI_NOEXC_REPORT_CFLAGS = $(WASI_NOEXC_CFLAGS) -DSP_EXC_ABORT_REPORT
SP_RT_WASI_NOEXC_REPORT_LIB = lib/wasm32-wasi/libspinel_rt_noexc_report.a

build/wasm32-wasi-noexc-report/regexp/%.o: lib/regexp/%.c $(RE_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) $(CROSS_SEC_FLAGS) $(RE_CASE_FLAGS) $(WASI_NOEXC_REPORT_CFLAGS) -Ilib/regexp -Ilib/regexp/shim $< -o $@

build/wasm32-wasi-noexc-report/wasi/%.o: lib/wasi/%.c $(WASI_SHIM_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) -Wno-all $(CROSS_SEC_FLAGS) $(WASI_NOEXC_REPORT_CFLAGS) -Ilib $< -o $@

build/wasm32-wasi-noexc-report/%.o: lib/%.c $(RT_HDRS) $(WASI_SHIM_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) -Wno-all $(CROSS_SEC_FLAGS) $(WASI_NOEXC_REPORT_CFLAGS) -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@

$(SP_RT_WASI_NOEXC_REPORT_LIB): $(patsubst lib/regexp/%.c,build/wasm32-wasi-noexc-report/regexp/%.o,$(RE_SRC)) \
                                $(patsubst lib/wasi/%.c,build/wasm32-wasi-noexc-report/wasi/%.o,$(wildcard lib/wasi/*.c)) \
                                $(addprefix build/wasm32-wasi-noexc-report/,$(addsuffix .o,$(RT_MEMBERS)))
	@mkdir -p $(@D)
	rm -f $@ && $(WASI_AR) rcs $@ $^

# --gc=none (#10699): both wasm archives again with -DSP_GC_NONE, as the
# native pair above (NOGC_DEF); the driver links one when the C carries the
# SPINEL_GC_NONE marker. The packages' wasm objects are shared with the
# collecting build: a root they register goes to storage nothing reads.
SP_RT_WASI_NOGC_LIB = lib/wasm32-wasi/libspinel_rt_nogc.a
SP_RT_WASI_NOEXC_NOGC_LIB = lib/wasm32-wasi/libspinel_rt_noexc_nogc.a

build/wasm32-wasi-nogc/regexp/%.o: lib/regexp/%.c $(RE_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) $(CROSS_SEC_FLAGS) $(RE_CASE_FLAGS) $(WASI_CFLAGS) $(NOGC_DEF) -Ilib/regexp -Ilib/regexp/shim $< -o $@

build/wasm32-wasi-nogc/wasi/%.o: lib/wasi/%.c $(WASI_SHIM_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) -Wno-all $(CROSS_SEC_FLAGS) $(WASI_CFLAGS) $(NOGC_DEF) -Ilib $< -o $@

build/wasm32-wasi-nogc/%.o: lib/%.c $(RT_HDRS) $(WASI_SHIM_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) -Wno-all $(CROSS_SEC_FLAGS) $(WASI_CFLAGS) $(NOGC_DEF) -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@

$(SP_RT_WASI_NOGC_LIB): $(patsubst lib/regexp/%.c,build/wasm32-wasi-nogc/regexp/%.o,$(RE_SRC)) \
                        $(patsubst lib/wasi/%.c,build/wasm32-wasi-nogc/wasi/%.o,$(wildcard lib/wasi/*.c)) \
                        $(addprefix build/wasm32-wasi-nogc/,$(addsuffix .o,$(RT_MEMBERS) sp_gc_none))
	@mkdir -p $(@D)
	rm -f $@ && $(WASI_AR) rcs $@ $^

build/wasm32-wasi-noexc-nogc/regexp/%.o: lib/regexp/%.c $(RE_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) $(CROSS_SEC_FLAGS) $(RE_CASE_FLAGS) $(WASI_NOEXC_CFLAGS) $(NOGC_DEF) -Ilib/regexp -Ilib/regexp/shim $< -o $@

build/wasm32-wasi-noexc-nogc/wasi/%.o: lib/wasi/%.c $(WASI_SHIM_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) -Wno-all $(CROSS_SEC_FLAGS) $(WASI_NOEXC_CFLAGS) $(NOGC_DEF) -Ilib $< -o $@

build/wasm32-wasi-noexc-nogc/%.o: lib/%.c $(RT_HDRS) $(WASI_SHIM_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) -Wno-all $(CROSS_SEC_FLAGS) $(WASI_NOEXC_CFLAGS) $(NOGC_DEF) -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@

$(SP_RT_WASI_NOEXC_NOGC_LIB): $(patsubst lib/regexp/%.c,build/wasm32-wasi-noexc-nogc/regexp/%.o,$(RE_SRC)) \
                              $(patsubst lib/wasi/%.c,build/wasm32-wasi-noexc-nogc/wasi/%.o,$(wildcard lib/wasi/*.c)) \
                              $(addprefix build/wasm32-wasi-noexc-nogc/,$(addsuffix .o,$(RT_MEMBERS) sp_gc_none))
	@mkdir -p $(@D)
	rm -f $@ && $(WASI_AR) rcs $@ $^

BUNDLED_NATIVE_WASI_NOEXC_OBJS = $(patsubst %_wasi.o,%_wasi_noexc.o,$(BUNDLED_NATIVE_WASI_OBJS))
packages/%_wasi_noexc.o: packages/%.c lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_setjmp.h $(WASI_SHIM_HDRS)
	$(WASI_CC) -c $(COPT) -Wno-all $(CROSS_SEC_FLAGS) $(WASI_NOEXC_CFLAGS) -Ilib -I$(@D) $< -o $@

wasm-rt: $(SP_RT_WASI_LIB) $(BUNDLED_NATIVE_WASI_OBJS) $(SP_RT_WASI_NOEXC_LIB) $(SP_RT_WASI_NOEXC_REPORT_LIB) $(BUNDLED_NATIVE_WASI_NOEXC_OBJS) $(SP_RT_WASI_NOGC_LIB) $(SP_RT_WASI_NOEXC_NOGC_LIB)

# A few of the corpus's programs built with --target=wasm32-wasi and run
# under wasmtime (WASMTIME, default: the one on PATH) against their expected
# output: exceptions (the sjlj lowering), regexps, floats, a Bignum, a
# bundled package, a 32-bit Integer. Every program, --exceptions=abort's
# too, is also built as a --jobs=2 split and an --incremental build, which
# compile parts and link them with wasm-ld, and one is built again warm,
# every unit from the cache. Not in the gate: it needs the sdk and an
# engine. `make wasm-test` where both are. A program with
# `# spinel: wasm-int-overflow: MODE` is built in that overflow mode. One
# with `# spinel: wasm-c-noinline: FN...` (or `wasm-c-inline: FN...`) is
# also emitted as C (-c), where each FN must (or must not) be SP_NOINLINE.
WASMTIME ?= wasmtime
WASM_TESTS = $(call rb_grep,-l '^\# spinel: wasm$$',test)
# --exceptions=abort: programs built without exception handling and run with
# the engine's exceptions off, which a module still holding one of their
# instructions fails to load; a raise must trap with its message
# (`# spinel: wasm-abort-raises: MESSAGE`); the refusals name the flag.
WASM_ABORT_TESTS = $(shell grep -l '^\# spinel: wasm-abort' test/wasm_abort/*.rb 2>/dev/null | xargs -r grep -L '^\# spinel: wasm-abort-refuse: ')
WASM_ABORT_REFUSE_TESTS = $(shell grep -l '^\# spinel: wasm-abort-refuse: ' test/wasm_abort/*.rb 2>/dev/null)
# WASM_ENGINE_REQUIRED=1 makes a missing engine a failure rather than a skip:
# the one job whose whole purpose is to prove these programs still link and run
# cannot report that by exiting 0 with "skipped" (#4807). CI sets it.
wasm-test: $(SPINEL) wasm-rt
	@if ! command -v $(WASMTIME) >/dev/null 2>&1; then \
	  if [ -n "$(WASM_ENGINE_REQUIRED)" ]; then echo "wasm-test: FAIL (no $(WASMTIME), and WASM_ENGINE_REQUIRED is set)"; exit 1; fi; \
	  echo "wasm-test: skipped (no $(WASMTIME))"; exit 0; fi; \
	tmp=$$(mktemp -d /tmp/spinel-wasm.XXXXXX); ok=1; \
	unset SPINEL_NO_CACHE; export SPINEL_SPLIT_STRICT=1 SPINEL_INCREMENTAL_STRICT=1 SPINEL_CACHE_DIR=$$tmp/cache; \
	for t in $(WASM_TESTS); do \
	  bn=$$(basename $$t .rb); \
	  ov=$$(sed -n "s/^# spinel: wasm-int-overflow: //p" $$t); \
	  ni=$$(sed -n "s/^# spinel: wasm-c-noinline: //p" $$t); il=$$(sed -n "s/^# spinel: wasm-c-inline: //p" $$t); \
	  if [ -n "$$ni$$il" ]; then \
	    if ! WASI_SDK=$(WASI_SDK) $(SPINEL) --target=wasm32-wasi -c --no-line-map $$t -o $$tmp/$$bn.c >/dev/null 2>$$tmp/$$bn.cerr; then \
	      echo "wasm-test: FAIL (-c) $$t"; head -3 $$tmp/$$bn.cerr; ok=0; \
	    else cok=1; \
	      for f in $$ni; do grep -Eq "^static SP_NOINLINE [^(]*[ *]$$f\(" $$tmp/$$bn.c || { echo "wasm-test: FAIL ($$f is not SP_NOINLINE) $$t"; cok=0; }; done; \
	      for f in $$il; do \
	        if ! grep -Eq "^static [^(]*[ *]$$f\(" $$tmp/$$bn.c; then echo "wasm-test: FAIL ($$f is not emitted) $$t"; cok=0; \
	        elif grep -Eq "^static [^(]*SP_NOINLINE [^(]*[ *]$$f\(" $$tmp/$$bn.c; then echo "wasm-test: FAIL ($$f is SP_NOINLINE) $$t"; cok=0; fi; \
	      done; \
	      if [ $$cok -eq 1 ]; then echo "wasm-test: pass (the C's noinline marks) $$t"; else ok=0; fi; fi; \
	  fi; \
	  for mode in plain --jobs=2 --incremental; do \
	    case $$mode in plain) m=; lbl=;; *) m=$$mode; lbl=" ($$mode)";; esac; \
	    if ! WASI_SDK=$(WASI_SDK) $(SPINEL) --target=wasm32-wasi $$m $${ov:+--int-overflow=$$ov} --no-line-map $$t -o $$tmp/$$bn.wasm >/dev/null 2>$$tmp/$$bn.build; then \
	      echo "wasm-test: FAIL (build$$lbl) $$t"; head -3 $$tmp/$$bn.build; ok=0; continue; fi; \
	    if grep -q 'unused' $$tmp/$$bn.build; then \
	      echo "wasm-test: FAIL (a flag the compile or the link does not use$$lbl) $$t"; grep 'unused' $$tmp/$$bn.build | head -3; ok=0; continue; fi; \
	    $(WASMTIME) run -W max-wasm-stack=16777216 --dir=. $$tmp/$$bn.wasm >$$tmp/$$bn.out 2>$$tmp/$$bn.err </dev/null; rc=$$?; \
	    if ! cmp -s $$tmp/$$bn.out $$t.expected; then echo "wasm-test: FAIL$$lbl $$t"; diff -u $$t.expected $$tmp/$$bn.out | head -6; head -3 $$tmp/$$bn.err; ok=0; \
	    elif [ $$rc -ne 0 ]; then echo "wasm-test: FAIL (exit $$rc$$lbl) $$t"; head -3 $$tmp/$$bn.err; ok=0; \
	    else echo "wasm-test: pass$$lbl $$t"; fi; \
	  done; \
	done; \
	for t in $(WASM_ABORT_TESTS); do \
	  bn=$$(basename $$t .rb); \
	  af=$$(sed -n 's/^# spinel: wasm-abort-flags: //p' $$t); \
	  for mode in plain --jobs=2 --incremental; do \
	    case $$mode in plain) m=; lbl="--exceptions=abort";; *) m=$$mode; lbl="--exceptions=abort $$mode";; esac; \
	    if ! WASI_SDK=$(WASI_SDK) $(SPINEL) --target=wasm32-wasi --exceptions=abort $$af $$m --no-line-map $$t -o $$tmp/$$bn.wasm >/dev/null 2>$$tmp/$$bn.build; then \
	      echo "wasm-test: FAIL (build, $$lbl) $$t"; head -3 $$tmp/$$bn.build; ok=0; continue; fi; \
	    if grep -q 'unused' $$tmp/$$bn.build; then \
	      echo "wasm-test: FAIL ($$lbl: a flag the compile or the link does not use) $$t"; grep 'unused' $$tmp/$$bn.build | head -3; ok=0; continue; fi; \
	    $(WASMTIME) run -W exceptions=n -W max-wasm-stack=16777216 --dir=. $$tmp/$$bn.wasm >$$tmp/$$bn.out 2>$$tmp/$$bn.err </dev/null; rc=$$?; \
	    want=$$(sed -n 's/^# spinel: wasm-abort-raises: //p' $$t); \
	    if ! cmp -s $$tmp/$$bn.out $$t.expected; then echo "wasm-test: FAIL ($$lbl) $$t"; diff -u $$t.expected $$tmp/$$bn.out | head -6; head -3 $$tmp/$$bn.err; ok=0; \
	    elif [ -n "$$want" ] && { [ $$rc -eq 0 ] || ! grep -qF "$$want" $$tmp/$$bn.err; }; then \
	      echo "wasm-test: FAIL ($$lbl: the raise did not trap with its message) $$t"; head -3 $$tmp/$$bn.err; ok=0; \
	    elif [ -z "$$want" ] && [ $$rc -ne 0 ]; then echo "wasm-test: FAIL ($$lbl: exit $$rc) $$t"; head -3 $$tmp/$$bn.err; ok=0; \
	    else echo "wasm-test: pass ($$lbl) $$t"; fi; \
	  done; \
	done; \
	for t in $(firstword $(WASM_TESTS)); do \
	  ov=$$(sed -n "s/^# spinel: wasm-int-overflow: //p" $$t); \
	  WASI_SDK=$(WASI_SDK) $(SPINEL) --target=wasm32-wasi --incremental $${ov:+--int-overflow=$$ov} --cache-stats --no-line-map $$t -o $$tmp/warm.wasm >/dev/null 2>$$tmp/warm.build; rc=$$?; \
	  if [ $$rc -eq 0 ] && grep -q '^spinel: cache: units=[0-9]* hit=[1-9][0-9]* miss=0 ' $$tmp/warm.build; then echo "wasm-test: pass (--incremental, warm: every unit from the cache) $$t"; \
	  else echo "wasm-test: FAIL (--incremental, warm: rc=$$rc, or a unit missed the cache) $$t"; grep '^spinel: cache:' $$tmp/warm.build | head -3; head -3 $$tmp/warm.build; ok=0; fi; \
	done; \
	unset SPINEL_SPLIT_STRICT SPINEL_INCREMENTAL_STRICT SPINEL_CACHE_DIR; \
	for t in $(WASM_ABORT_REFUSE_TESTS); do \
	  why=$$(sed -n 's/^# spinel: wasm-abort-refuse: //p' $$t); \
	  if WASI_SDK=$(WASI_SDK) $(SPINEL) --target=wasm32-wasi --exceptions=abort --no-line-map $$t -o $$tmp/r.wasm >/dev/null 2>$$tmp/r.err; then \
	    echo "wasm-test: FAIL (--exceptions=abort built what it must refuse) $$t"; ok=0; \
	  elif ! grep -qF "$$why" $$tmp/r.err; then echo "wasm-test: FAIL (--exceptions=abort refused without saying why) $$t"; head -3 $$tmp/r.err; ok=0; \
	  else echo "wasm-test: pass (--exceptions=abort refuses) $$t"; fi; \
	  if WASI_SDK=$(WASI_SDK) $(SPINEL) --target=wasm32-wasi --exceptions=abort -c --no-line-map $$t -o $$tmp/r.c >/dev/null 2>$$tmp/r.err; then \
	    echo "wasm-test: FAIL (--exceptions=abort -c wrote what the build refuses) $$t"; ok=0; \
	  elif ! grep -qF "$$why" $$tmp/r.err; then echo "wasm-test: FAIL (--exceptions=abort -c refused without saying why) $$t"; head -3 $$tmp/r.err; ok=0; \
	  else echo "wasm-test: pass (--exceptions=abort -c refuses) $$t"; fi; \
	done; \
	for t in test/gc_none_alloc.rb; do \
	  bn=$$(basename $$t .rb); \
	  for exc in "" --exceptions=abort; do \
	    lbl="--gc=none$${exc:+ $$exc}"; \
	    if ! WASI_SDK=$(WASI_SDK) $(SPINEL) --target=wasm32-wasi --gc=none $$exc --no-line-map $$t -o $$tmp/$$bn.wasm >/dev/null 2>$$tmp/$$bn.build; then \
	      echo "wasm-test: FAIL (build, $$lbl) $$t"; head -3 $$tmp/$$bn.build; ok=0; continue; fi; \
	    $(WASMTIME) run -W max-wasm-stack=16777216 --dir=. $$tmp/$$bn.wasm >$$tmp/$$bn.out 2>$$tmp/$$bn.err </dev/null; rc=$$?; \
	    if ! cmp -s $$tmp/$$bn.out $$t.expected; then echo "wasm-test: FAIL ($$lbl) $$t"; diff -u $$t.expected $$tmp/$$bn.out | head -6; head -3 $$tmp/$$bn.err; ok=0; \
	    elif [ $$rc -ne 0 ]; then echo "wasm-test: FAIL (exit $$rc, $$lbl) $$t"; head -3 $$tmp/$$bn.err; ok=0; \
	    else echo "wasm-test: pass ($$lbl) $$t"; fi; \
	  done; \
	done; \
	rm -rf $$tmp; [ $$ok -eq 1 ]

