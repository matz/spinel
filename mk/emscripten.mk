# ---- wasm32-emscripten runtime archives ----
# `spinel --target=wasm32-emscripten` links lib/wasm32-emscripten/libspinel_rt.a:
# the runtime compiled by emcc (EMCC, default: the one on PATH), for a
# program that runs in a browser (an HTML page with WebGL, input and audio:
# raylib's PLATFORM_WEB, SDL) or under Node. Emscripten carries the POSIX
# surface wasi-libc leaves out, so lib/wasi's stand-ins are not used; its
# one gap the runtime meets is stack switching, which lib/emscripten fills
# the way wasm32-wasi does (the context calls fail, a Fiber raises).
# setjmp/longjmp, which carry exceptions, are Emscripten's JS-based ones
# (-sSUPPORT_LONGJMP=emscripten): no engine flag is needed to run the module.
# The same five archives as wasm32-wasi (with and without exceptions, the
# abort runtime's report form, --gc=none of each), and the bundled packages'
# `<stem>_em.o` / `<stem>_em_noexc.o`. Not built by default: `make
# emscripten-rt` on demand, where emcc is.
EMCC ?= emcc
EMAR ?= emar
EM_CFLAGS = -sSUPPORT_LONGJMP=emscripten
EM_NOEXC_CFLAGS = -DSP_EXC_ABORT
EM_SHIM_SRC = $(wildcard lib/emscripten/*.c)

SP_RT_EM_LIB = lib/wasm32-emscripten/libspinel_rt.a
SP_RT_EM_NOEXC_LIB = lib/wasm32-emscripten/libspinel_rt_noexc.a
SP_RT_EM_NOEXC_REPORT_LIB = lib/wasm32-emscripten/libspinel_rt_noexc_report.a
SP_RT_EM_NOGC_LIB = lib/wasm32-emscripten/libspinel_rt_nogc.a
SP_RT_EM_NOEXC_NOGC_LIB = lib/wasm32-emscripten/libspinel_rt_noexc_nogc.a

# $(call em_rt_variant,DIR,ARCHIVE,FLAGS): the objects of one archive under
# build/DIR, compiled with FLAGS, and the archive itself.
define em_rt_variant
build/$(1)/regexp/%.o: lib/regexp/%.c $$(RE_HDRS)
	@mkdir -p $$(@D)
	$$(EMCC) -c $$(COPT) $$(CROSS_SEC_FLAGS) $$(RE_CASE_FLAGS) $(3) -Ilib/regexp -Ilib/regexp/shim $$< -o $$@

build/$(1)/emscripten/%.o: lib/emscripten/%.c
	@mkdir -p $$(@D)
	$$(EMCC) -c $$(COPT) -Wno-all $$(CROSS_SEC_FLAGS) $(3) -Ilib $$< -o $$@

build/$(1)/%.o: lib/%.c $$(RT_HDRS)
	@mkdir -p $$(@D)
	$$(EMCC) -c $$(COPT) -Wno-all $$(CROSS_SEC_FLAGS) $(3) -Ilib -Ilib/regexp -Ilib/regexp/shim $$< -o $$@

$(2): $$(patsubst lib/regexp/%.c,build/$(1)/regexp/%.o,$$(RE_SRC)) \
      $$(patsubst lib/emscripten/%.c,build/$(1)/emscripten/%.o,$$(EM_SHIM_SRC)) \
      $$(addprefix build/$(1)/,$$(addsuffix .o,$$(RT_MEMBERS)))
	@mkdir -p $$(@D)
	rm -f $$@ && $$(EMAR) rcs $$@ $$^
endef

$(eval $(call em_rt_variant,wasm32-emscripten,$(SP_RT_EM_LIB),$(EM_CFLAGS)))
$(eval $(call em_rt_variant,wasm32-emscripten-noexc,$(SP_RT_EM_NOEXC_LIB),$(EM_NOEXC_CFLAGS)))
$(eval $(call em_rt_variant,wasm32-emscripten-noexc-report,$(SP_RT_EM_NOEXC_REPORT_LIB),$(EM_NOEXC_CFLAGS) -DSP_EXC_ABORT_REPORT))
$(eval $(call em_rt_variant,wasm32-emscripten-nogc,$(SP_RT_EM_NOGC_LIB),$(EM_CFLAGS) $(NOGC_DEF)))
$(eval $(call em_rt_variant,wasm32-emscripten-noexc-nogc,$(SP_RT_EM_NOEXC_NOGC_LIB),$(EM_NOEXC_CFLAGS) $(NOGC_DEF)))

# the bundled packages, as for wasm32-wasi: openssl is glue over a system
# libssl, ffi over libffi, pty over a pseudo-terminal, none of which is here
BUNDLED_NATIVE_EM_OBJS = $(patsubst %.o,%_em.o,$(filter-out packages/openssl/% packages/ffi/% packages/pty/%,$(BUNDLED_NATIVE_OBJS)))
BUNDLED_NATIVE_EM_NOEXC_OBJS = $(patsubst %_em.o,%_em_noexc.o,$(BUNDLED_NATIVE_EM_OBJS))
PKG_EM_HDRS = lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_setjmp.h
packages/%_em.o: packages/%.c $(PKG_EM_HDRS)
	$(EMCC) -c $(COPT) -Wno-all $(CROSS_SEC_FLAGS) $(EM_CFLAGS) -Ilib -I$(@D) $< -o $@
packages/%_em_noexc.o: packages/%.c $(PKG_EM_HDRS)
	$(EMCC) -c $(COPT) -Wno-all $(CROSS_SEC_FLAGS) $(EM_NOEXC_CFLAGS) -Ilib -I$(@D) $< -o $@

emscripten-rt: $(SP_RT_EM_LIB) $(SP_RT_EM_NOEXC_LIB) $(SP_RT_EM_NOEXC_REPORT_LIB) $(SP_RT_EM_NOGC_LIB) $(SP_RT_EM_NOEXC_NOGC_LIB) \
               $(BUNDLED_NATIVE_EM_OBJS) $(BUNDLED_NATIVE_EM_NOEXC_OBJS)

# emscripten-test: the `# spinel: wasm` programs (wasm-test's) built for
# wasm32-emscripten and run under Node against their expected output, linked
# with -sNODERAWFS=1 so they see the host's files from here, as wasm-test's
# `--dir=.` gives wasmtime's modules. Not in
# the gate: it needs emcc and node. `make emscripten-test` where both are;
# EM_ENGINE_REQUIRED=1 makes a missing one a failure rather than a skip.
NODE ?= node
# (the tools are asked for first: the archives are built only where emcc is)
emscripten-test: $(SPINEL)
	@if ! command -v $(EMCC) >/dev/null 2>&1 || ! command -v $(NODE) >/dev/null 2>&1; then \
	  if [ -n "$(EM_ENGINE_REQUIRED)" ]; then echo "emscripten-test: FAIL (no $(EMCC) or $(NODE), and EM_ENGINE_REQUIRED is set)"; exit 1; fi; \
	  echo "emscripten-test: skipped (no $(EMCC) or $(NODE))"; exit 0; fi; \
	$(MAKE) --no-print-directory emscripten-rt || exit 1; \
	tmp=$$(mktemp -d /tmp/spinel-em.XXXXXX); ok=1; \
	for t in $(WASM_TESTS); do \
	  bn=$$(basename $$t .rb); \
	  ov=$$(sed -n "s/^# spinel: wasm-int-overflow: //p" $$t); \
	  if ! EMCC=$(EMCC) $(SPINEL) --target=wasm32-emscripten $${ov:+--int-overflow=$$ov} --no-line-map --link -sNODERAWFS=1 $$t -o $$tmp/$$bn.js >/dev/null 2>$$tmp/$$bn.build; then \
	    echo "emscripten-test: FAIL (build) $$t"; head -3 $$tmp/$$bn.build; ok=0; continue; fi; \
	  $(NODE) $$tmp/$$bn.js >$$tmp/$$bn.out 2>$$tmp/$$bn.err </dev/null; rc=$$?; \
	  if ! cmp -s $$tmp/$$bn.out $$t.expected; then echo "emscripten-test: FAIL $$t"; diff -u $$t.expected $$tmp/$$bn.out | head -6; head -3 $$tmp/$$bn.err; ok=0; \
	  elif [ $$rc -ne 0 ]; then echo "emscripten-test: FAIL (exit $$rc) $$t"; head -3 $$tmp/$$bn.err; ok=0; \
	  else echo "emscripten-test: pass $$t"; fi; \
	done; \
	rm -rf $$tmp; \
	if [ $$ok -eq 1 ]; then echo "emscripten-test: pass"; else exit 1; fi
