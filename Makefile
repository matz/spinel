# Spinel AOT Compiler - Makefile
#
# Usage:
#   make              Build the C compiler (runtime + spinel + tools)
#   make test         Run the feature tests (always a fresh run)
#   make bench        Run benchmarks vs CRuby
#   make bench-compile  Time analysis/emission on a synthetic program at K=100, 200
#   make optcarrot    End-to-end optcarrot integration test
#   make rubyboy      End-to-end Rubyboy integration test
#   make check        Fast pre-commit: rebuild + tests
#   make gate         Full pre-push: test || bench || optcarrot (reuses the
#                     passes of unchanged programs, see RUN_ONE_TEST)
#   make gate-full    The same with GATE_CACHE=0: every program built and run
#   make clean        Remove built binaries

# COPT: optimization level override. Default -O2 for release builds.
# Set `COPT=-O0 -g0` in config.mk for fast iteration / debugging.
# A command-line `make COPT=-O0` takes precedence.
COPT ?= -O2
# PORTABLE=1 compiles the runtime and the test programs with -DSP_PORTABLE:
# every fallback in lib/sp_compat.h, even where the GNU extension exists, so a
# GCC or clang tree runs the code a plain C compiler would get. Use a tree of
# its own (the objects differ).
ifeq ($(PORTABLE),1)
COPT += -DSP_PORTABLE
endif
# Machine-local overrides (gitignored config.mk is a common dev pattern).
-include config.mk
# Shared toolchain configuration (CC wrapping, CFLAGS, stamps, …).
include common.mk

# Prism library: prefer vendor/prism (fetched via `make deps`), then fall
# back to the Prism gem if one is installed. Override with PRISM_DIR=…
PRISM_VERSION ?= 1.9.0
ifneq ($(wildcard vendor/prism/include/prism.h),)
  PRISM_DIR ?= vendor/prism
else
  PRISM_DIR ?= $(shell ruby -rprism -e 'puts $$LOADED_FEATURES.grep(/prism/).first.sub(%r{/lib/.*}, "")' 2>/dev/null)
endif

PRISM_INC    = $(PRISM_DIR)/include
PRISM_SRC    = $(wildcard $(PRISM_DIR)/src/*.c) $(wildcard $(PRISM_DIR)/src/util/*.c)
PRISM_OBJ    = $(patsubst $(PRISM_DIR)/src/%.c,build/prism/%.o,$(PRISM_SRC))
PRISM_LIB    = build/libprism.a

# rbs C parser. Fetched via `make deps` from rubygems.org. Consumed by
# spinel_rbs_extract to produce a seed file for the analyzer.
RBS_VERSION ?= 4.0.1
RBS_DIR      = vendor/rbs
RBS_INC      = $(RBS_DIR)/include
RBS_SRC      = $(wildcard $(RBS_DIR)/src/*.c) $(wildcard $(RBS_DIR)/src/util/*.c)
RBS_OBJ      = $(patsubst $(RBS_DIR)/src/%.c,build/rbs/%.o,$(RBS_SRC))
RBS_LIB      = build/librbs.a

.PHONY: entry-names-check ty-setter-check imemo-shadow-test imemo-shadow-corpus int-min-test all hooks share-strings-test line-map-check unit-stability-test incremental-test incremental-bench gate-tool-test regexp wasm-rt wasm-test rbs_extract rbs-test rbs-seed-test inline-rbs-test rbs-seed-extractor cident plan-check-test method-table-check timing-test shadow-check signal-default-test source-marker-test magic-comment-test repr-check-test run-scale-test gate-costs arm-check-test traits-check-test poly-cold-test bop-arity-check-test bop-callbacks-test bop-share-check-test share-spec-check bop-callbacks-check arity-spec-check runtime-gvar-check builtin-method-tables-check builtin-method-tables-regen value-edges-check value-edges-regen implied-calls-check implied-calls-regen implied-calls-test lower-rows-check node-kinds-check node-kinds-regen package-facts-check package-facts-regen value-pos-test re-lit-test reject-test cli-opts-test link-names-test reach-test defer-refusals-test check-stores-test backtrace-test gc-minor-test thread-puts-test ext-test ext-cruby-test alloc-report-test no-bigint-test no-alloc-report-test rubyspec rubyspec-gate spin-check \ repr-diff c-costs alloc-diff \
        test test-run clean-test-results regen-rbs-expected \
        regen-expected regen-expected-err bench optcarrot gate gate-full check gate-legs gate-test gate-bench gc-phases-test gc-stress-test threaded-render-test gc-locality-test test-corpus test-corpus-summary \
        gate-optcarrot rubyboy gate-rubyboy scale-test clean install uninstall deps tools

# `make all` includes the RBS extractor when vendor/rbs has been fetched
# (via `make deps`); without it the extractor is silently omitted. Built under
# build/ like other intermediates; rbs-seed-test copies it beside $(SPINEL),
# where main.c looks for it as a sibling at runtime.
RBS_EXTRACT_BIN = build/spinel_rbs_extract
# The compiler reads inline RBS comments itself (src/inline_rbs.c) when the
# rbs C parser is there to read them with; built without it, a program with
# such comments is told they are not applied (docs/inline-rbs.md).
ifneq ($(wildcard $(RBS_INC)/rbs/parser.h),)
  RBS_EXTRACT_TARGET = $(RBS_EXTRACT_BIN)
  INLINE_RBS_CFLAGS = -DSPINEL_INLINE_RBS -I$(RBS_INC)
  INLINE_RBS_LIBS = build/csrc/rbs_map.o $(RBS_LIB)
else
  RBS_EXTRACT_TARGET =
  INLINE_RBS_CFLAGS =
  INLINE_RBS_LIBS =
endif

# The single Spinel binary (compiler + cc driver). Defined here, before the
# `all` rule, because a rule's prerequisites are expanded as it is read.
# Built into bin/ alongside the companion tools (spinel-doctor, ...); bin/ sits
# beside lib/ so the binary resolves its runtime lib via ../lib, same as before.
SPINEL = bin/spinel

# Bundled carried-C spin packages (Path B). Defined here, before `all`, because
# GNU Make expands a rule's prerequisites immediately when the rule is read -- a
# definition further down would expand to empty in `all`'s prereq list. The
# build rule + rationale live further below (near the runtime archive).
# The probe compiles AND LINKS a use of the API sp_openssl.c needs, not just
# the header: a system with headers but no libssl, or one too old for
# TLS_client_method, would otherwise pass the header check and fail at the
# package's own link.
#
# KEG-ONLY INSTALLS. On a Homebrew host the headers and libraries are real
# but off the default search path, so a bare $(CC) fails this probe and the
# whole package -- sp_openssl.o, `require "openssl"`, and every
# packages/openssl/test/*.rb -- drops out of the build without saying so.
# A green `make test` there has not exercised the package at all, which is
# how an .expected file for it can be written from a run that never
# happened.
#
# So: probe bare first, and only if that fails ask for a prefix and probe
# AGAIN with -I/-L. A prefix is trusted only when it passes the same
# compile-and-link probe, so a stale or partial install cannot flip this to
# yes and then fail at the package's own link. On a host where the bare
# probe already passes, nothing below runs and the build is unchanged.
# TWO questions, because they have different answers. The link probe says
# libssl is here and usable. The syntax-only compile of the package's own
# source says THIS file can be built against it -- a version floor, a renamed
# API, a missing macro. A header set that answers the first and not the second
# (LibreSSL 3.1.5, whose TLS_client_method exists but whose evp.h has no
# EVP_CTRL_AEAD_SET_IVLEN) used to pass the probe and then stop `make` in the
# middle with a #error. Compiling the real file rather than a copy of its
# version guard is what keeps the two from drifting (#4253).
SP_OSSL_PROBE = $(shell d=$$(mktemp -d) && printf '\043include <openssl/ssl.h>\nint main(void){return TLS_client_method()!=0;}\n' > $$d/p.c 2>/dev/null && $(CC) $(1) $$d/p.c -lssl -lcrypto -o $$d/p >/dev/null 2>&1 && $(CC) $(1) -fsyntax-only -Ilib -Ipackages/openssl packages/openssl/sp_openssl.c >/dev/null 2>&1 && echo yes; rm -rf $$d)
OPENSSL_AVAILABLE := $(call SP_OSSL_PROBE,)
ifneq ($(OPENSSL_AVAILABLE),yes)
# `brew --prefix` first: it knows a non-default HOMEBREW_PREFIX, which the
# hardcoded pair below does not. The pair is the fallback for a host with
# the install but without brew on PATH (a CI image that untars it, say).
OPENSSL_PREFIX := $(firstword $(wildcard \
    $(shell brew --prefix openssl@3 2>/dev/null) \
    $(shell brew --prefix openssl 2>/dev/null) \
    /opt/homebrew/opt/openssl@3 /usr/local/opt/openssl@3))
ifneq ($(OPENSSL_PREFIX),)
OPENSSL_CPPFLAGS := -I$(OPENSSL_PREFIX)/include
OPENSSL_LDFLAGS  := -L$(OPENSSL_PREFIX)/lib
OPENSSL_AVAILABLE := $(call SP_OSSL_PROBE,$(OPENSSL_CPPFLAGS) $(OPENSSL_LDFLAGS))
ifeq ($(OPENSSL_AVAILABLE),yes)
# The compiler shells out to cc for a program's final link, and the -lssl
# that openssl.rb's ffi_lib puts on that line needs the -L too. Exported
# rather than threaded through each recipe because the link happens inside
# `bin/spinel`, one process further down. Set ONLY on a host that needed a
# prefix, so a default host's environment is untouched.
export CPATH := $(OPENSSL_PREFIX)/include$(if $(CPATH),:$(CPATH))
export LIBRARY_PATH := $(OPENSSL_PREFIX)/lib$(if $(LIBRARY_PATH),:$(LIBRARY_PATH))
# LIBRARY_PATH is the LINKER's search path; it says nothing to the loader.
# On macOS that is enough -- a Homebrew dylib's install name is absolute
# (`otool -D` on libssl.dylib prints the keg path), so a linked binary
# already knows where to find it at run time. An ELF host is the other way
# round: the -L leaves no RUNPATH behind, so a package test would link and
# then die at exec with `libssl.so.3: cannot open shared object file`. Same
# reason as the two above for being an export rather than a flag -- the run
# is a child process of the test recipe.
export LD_LIBRARY_PATH := $(OPENSSL_PREFIX)/lib$(if $(LD_LIBRARY_PATH),:$(LD_LIBRARY_PATH))
# The exports above live only as long as `make`: a `spinel` run afterwards
# (or `spin build`) linked `-lssl` with no -L and failed with `library
# 'ssl' not found` (#7191). The probed directory is recorded in the
# compiler (spinel_rev.h), which puts it beside the package's -l flags.
# Exported too: a `$(MAKE)` from a recipe (`make gate`) inherits the CPATH
# and LIBRARY_PATH above, so its own first probe passes without a prefix
# and this block is skipped there; it reads the directory from the
# environment instead of rewriting spinel_rev.h with an empty one.
export SPINEL_OPENSSL_LIBDIR := $(OPENSSL_PREFIX)/lib
endif
endif
endif
BUNDLED_NATIVE_OBJS = packages/json/sp_json.o packages/stringio/sp_stringio.o packages/strscan/sp_strscan.o packages/base64/sp_base64.o packages/tmpdir/sp_tmpdir.o packages/etc/sp_etc.o packages/syslog/sp_syslog.o packages/zlib/sp_zlib.o packages/pty/sp_pty.o
ifeq ($(OPENSSL_AVAILABLE),yes)
BUNDLED_NATIVE_OBJS += packages/openssl/sp_openssl.o
endif
# ffi is glue over the SYSTEM libffi (and dlopen), so like openssl it is built
# only where the headers are: without its object `require "ffi"` is the
# builtin FFI DSL's, as before the package. -lffi reaches the link line
# through ffi.rb's ffi_lib. The probe compiles the real file.
LIBFFI_PREFIX := $(firstword $(wildcard $(shell brew --prefix libffi 2>/dev/null)))
LIBFFI_CPPFLAGS := $(shell pkg-config --cflags libffi 2>/dev/null)
LIBFFI_LIBDIR := $(patsubst -L%,%,$(firstword $(filter -L%,$(shell pkg-config --libs-only-L libffi 2>/dev/null))))
# No pkg-config entry: a Homebrew keg is still a known place to look.
ifeq ($(strip $(LIBFFI_CPPFLAGS)$(LIBFFI_LIBDIR)),)
ifneq ($(LIBFFI_PREFIX),)
LIBFFI_CPPFLAGS := -I$(LIBFFI_PREFIX)/include
LIBFFI_LIBDIR := $(LIBFFI_PREFIX)/lib
endif
endif
# The probe's scratch is under build/, not mktemp's: a sandboxed build whose
# temporary directory is not writable answered "no" here, and left sp_ffi.o
# unbuilt with no word of it (#12868).
FFI_AVAILABLE := $(shell d=build/.ffi-probe && mkdir -p $$d && printf 'int main(void){return 0;}\n' > $$d/p.c 2>/dev/null && $(CC) $$d/p.c $(if $(LIBFFI_LIBDIR),-L$(LIBFFI_LIBDIR)) -lffi -o $$d/p >/dev/null 2>&1 && $(CC) $(LIBFFI_CPPFLAGS) -fsyntax-only -Ilib -Ipackages/ffi packages/ffi/sp_ffi.c >/dev/null 2>&1 && echo yes; rm -f build/.ffi-probe/p build/.ffi-probe/p.c)
# A libffi outside the default search path: the -lffi that ffi.rb's ffi_lib
# puts on a program's link line, and the loader at run time, need the
# directory too -- exported for the same reasons as OPENSSL_PREFIX's above.
ifneq ($(LIBFFI_LIBDIR),)
export LIBRARY_PATH := $(LIBFFI_LIBDIR)$(if $(LIBRARY_PATH),:$(LIBRARY_PATH))
export LD_LIBRARY_PATH := $(LIBFFI_LIBDIR)$(if $(LD_LIBRARY_PATH),:$(LD_LIBRARY_PATH))
endif
# The package lays out pointers and `long` as 64-bit: not on a 32-bit target.
ifeq ($(SPINEL_INT_BITS),32)
FFI_AVAILABLE := no
endif
ifeq ($(FFI_AVAILABLE),yes)
BUNDLED_NATIVE_OBJS += packages/ffi/sp_ffi.o
endif
# A package the target has no such facility for (pty on Windows, as CRuby
# builds no ext/pty there): PLATFORM_NO_PKG_OBJS, set by win32.mk.
BUNDLED_NATIVE_OBJS := $(filter-out $(PLATFORM_NO_PKG_OBJS),$(BUNDLED_NATIVE_OBJS))
# Threaded variant of every bundled package object. A program that uses threads
# compiles its TU (and links the runtime archive) with -DSP_THREADS, which makes
# the runtime's per-worker globals thread-local; a package object built without
# it references them as non-TLS and the link fails (#3342). The driver picks the
# matching variant.
BUNDLED_NATIVE_MT_OBJS = $(BUNDLED_NATIVE_OBJS:.o=_mt.o)
PKG_MT_FLAGS = -DSP_THREADS -ftls-model=initial-exec
# Bundled packages with a C extension (#7210): packages/<p>/spin.toml has a
# [cext.*] recipe, and the extension is compiled from its source by the
# recorder and the bridge (bin/spinel-cext-build --bundle) into
# packages/<p>/build/cext, with its declarations written beside the
# package's Ruby as <p>/<require>.rb (tools/cext-build.rb bundle), where
# the compiler's package tier finds them; their `__cext_link` names the
# archive and the libraries, which the driver and RUN_ONE_TEST link. racc's
# cparse needs nothing of the system; sqlite3 is built where pkg-config
# finds libsqlite3, and `require "sqlite3"` fails to load elsewhere.
SQLITE3_CFLAGS := $(shell pkg-config --cflags sqlite3 2>/dev/null)
SQLITE3_LIBS := $(shell pkg-config --libs sqlite3 2>/dev/null || echo -lsqlite3)
SQLITE3_AVAILABLE := $(shell d=$$(mktemp -d) && printf '\043include <sqlite3.h>\nint main(void){return sqlite3_libversion_number()==0;}\n' > $$d/p.c 2>/dev/null && $(CC) $(SQLITE3_CFLAGS) $$d/p.c $(SQLITE3_LIBS) -o $$d/p >/dev/null 2>&1 && echo yes; rm -rf $$d)
BUNDLED_CEXT_PKGS := racc
ifeq ($(SQLITE3_AVAILABLE),yes)
BUNDLED_CEXT_PKGS += sqlite3
endif
BUNDLED_CEXT_STAMPS := $(foreach p,$(BUNDLED_CEXT_PKGS),packages/$(p)/build/cext/complete)
BUNDLED_CEXT_LOADERS := packages/racc/racc/cparse.rb packages/sqlite3/sqlite3/sqlite3_native.rb
define BUNDLED_CEXT_RULE
packages/$(1)/build/cext/complete: packages/$(1)/spin.toml $$(wildcard packages/$(1)/ext/*.c packages/$(1)/ext/*/*.c packages/$(1)/ext/*/*.h) bin/spinel-cext-build lib/libspinel_cext_rt.a lib/libspinel_cext_rt_mt.a tools/cext-build.rb tools/cext-record.rb tools/cext/recorder.c include/ruby.h include/ruby/spinel_record.h include/ruby/encoding.h
	bin/spinel-cext-build --bundle packages/$(1) packages/$(1)/build/cext "$$(CC)"
endef
$(foreach p,$(BUNDLED_CEXT_PKGS),$(eval $(call BUNDLED_CEXT_RULE,$(p))))
.PHONY: bundled-cext
bundled-cext: $(BUNDLED_CEXT_STAMPS)

# A bare `make` builds `all`: the rules the eval above defines come first in
# the file, and without this the first of them (racc's stamp) was the goal.
.DEFAULT_GOAL := all
all: regexp $(SPINEL) $(RBS_EXTRACT_TARGET) tools $(BUNDLED_NATIVE_OBJS) $(BUNDLED_NATIVE_MT_OBJS) lib/spinel_rt_responds_generated.h $(BUNDLED_CEXT_STAMPS)

# ---- Dependencies ----
deps: vendor/prism/include/prism/diagnostic.h vendor/rbs/include/rbs/parser.h

# Download the pre-built Prism gem from rubygems.org and extract its C
# sources (the .gem ships the generated headers -- no rake/bundler needed).
vendor/prism/include/prism/diagnostic.h:
	@mkdir -p vendor/prism
	@echo "Fetching prism v$(PRISM_VERSION) from rubygems.org..."
	@tmpdir=$$(mktemp -d); \
	 curl -sL -o $$tmpdir/prism-$(PRISM_VERSION).gem https://rubygems.org/gems/prism-$(PRISM_VERSION).gem && \
	 tar -xf $$tmpdir/prism-$(PRISM_VERSION).gem -C $$tmpdir data.tar.gz; \
	 tar -xzf $$tmpdir/data.tar.gz -C vendor/prism; \
	 rm -rf $$tmpdir
	@test -f $@ && echo "prism v$(PRISM_VERSION) ready at vendor/prism"

# Same shape: download the rbs gem and extract its bundled C parser.
vendor/rbs/include/rbs/parser.h:
	@mkdir -p vendor/rbs
	@echo "Fetching rbs v$(RBS_VERSION) from rubygems.org..."
	@tmpdir=$$(mktemp -d); \
	 curl -sL -o $$tmpdir/rbs-$(RBS_VERSION).gem https://rubygems.org/gems/rbs-$(RBS_VERSION).gem && \
	 tar -xf $$tmpdir/rbs-$(RBS_VERSION).gem -C $$tmpdir data.tar.gz; \
	 tar -xzf $$tmpdir/data.tar.gz -C vendor/rbs; \
	 rm -rf $$tmpdir
	@test -f $@ && echo "rbs v$(RBS_VERSION) ready at vendor/rbs"

# A source archive that builds with no network: the tree at HEAD as git sees
# it, plus the two vendored parsers `make deps` would otherwise fetch from
# rubygems.org (#4447). Named after the release the tree belongs to (the same
# string `spinel --version` prints), so `make dist` at a release tag is the
# release's own tarball; .github/workflows/release.yml attaches it to the
# GitHub release when a tag is pushed. The recipient runs `make` -- `deps` is
# already satisfied by the vendored sources -- and needs only a C compiler.
DIST_RELEASE = $(shell git describe --tags --match '[0-9][0-9][0-9][0-9].[0-9][0-9].[0-9][0-9]' \
                 --match '[0-9][0-9][0-9][0-9].[0-9][0-9].[0-9][0-9].[0-9]*' 2>/dev/null \
                 | sed -e 's/^$$/unreleased/' -e 's/-\([0-9][0-9]*\)-g[0-9a-f]*$$/+\1/')
DIST_NAME = spinel-$(if $(DIST_RELEASE),$(DIST_RELEASE),unreleased)
.PHONY: dist
dist: deps
	@mkdir -p build/dist
	@rm -rf build/dist/$(DIST_NAME) build/dist/$(DIST_NAME).tar.xz
	git archive --format=tar --prefix=$(DIST_NAME)/ HEAD | tar -xf - -C build/dist
	@printf '%s\n%s\n' "$$(git rev-parse --short HEAD)" "$(DIST_RELEASE)" > build/dist/$(DIST_NAME)/.spinel-dist
	@mkdir -p build/dist/$(DIST_NAME)/vendor
	cp -R vendor/prism vendor/rbs build/dist/$(DIST_NAME)/vendor/
	tar -C build/dist -cJf build/dist/$(DIST_NAME).tar.xz $(DIST_NAME)
	@rm -rf build/dist/$(DIST_NAME)
	@ls -l build/dist/$(DIST_NAME).tar.xz

# If PRISM_DIR ended up empty (no vendor/prism, no gem), halt with a clear
# message before trying to build anything that needs it.
ifeq ($(PRISM_DIR),)
regexp all: prism-missing
prism-missing:
	@echo "Error: Prism not found."; \
	 echo "  Run 'make deps' to fetch libprism into vendor/prism,"; \
	 echo "  or install the prism gem (gem install prism),"; \
	 echo "  or set PRISM_DIR=/path/to/prism manually."; \
	 exit 1
endif

# Archives are written without member dates: macOS ar stamps each member with
# the time it was added, so two builds of the same objects gave different
# archives, and the gate's result cache, whose fingerprint hashes the runtime
# archives, started empty after every rebuild and in every other checkout.
# ZERO_AR_DATE=1 makes ar write zero instead; GNU ar ignores the variable.
AR_DET = ZERO_AR_DATE=1

# ---- Prism static library ----

build/libprism.a: $(PRISM_OBJ)
	@mkdir -p build
	$(AR_DET) ar rcs $@ $^

build/prism/%.o: $(PRISM_DIR)/src/%.c
	@mkdir -p $(dir $@)
	$(CC) -c $(COPT) -I$(PRISM_INC) -I$(PRISM_DIR)/src $< -o $@

# ---- rbs static library ----

build/librbs.a: $(RBS_OBJ)
	@mkdir -p build
	$(AR_DET) ar rcs $@ $^

build/rbs/%.o: $(RBS_DIR)/src/%.c
	@mkdir -p $(dir $@)
	$(CC) -c $(COPT) -Wno-all -I$(RBS_INC) -I$(RBS_DIR)/src $< -o $@

# ---- C compiler (src/) ----
# The single-binary C reimplementation of the analyzer + code generator.
# Links src/spinel_parse.c, the library copy of the Prism walk (no main();
# exposes sp_parse_file).
# `spinel` is the single binary: it emits C and then drives cc to link it.
# (SPINEL itself is defined above, just before the `all` target.)

SPINEL_HDRS = src/cext_bridge.h src/builtin_ops.h src/builtin_callbacks.inc src/implied_calls.inc src/implicit_calls.h src/builtin_name_traits.inc src/core_class_methods.inc src/core_singleton_methods.inc src/builtin_zero_ops.inc src/builtin_arity.inc src/builtin_method_tables.inc src/builtin_share_pure.inc src/codegen_call_arms.h src/builtin_names.h lib/sp_builtin_classes.h lib/sp_kernel_private.h src/package_facts.inc src/ty_traits.inc src/call_plan.h src/value_pos.h src/implied_calls.h src/value_pos_arms.inc src/value_pos_edges.inc src/node_kinds.inc src/codegen_poly.h src/repr.h src/holder.h src/share.h src/node_table.h src/codegen.h src/codegen_internal.h src/types.h src/compiler.h src/analyze.h src/analyze_internal.h src/ffi_spec.h src/csplit.h src/ct_value.h src/ct_eval.h $(PLATFORM_HDRS)
build/csrc/analyze_desugar.o build/csrc-work/analyze_desugar.o build/csrc/codegen_call.o build/csrc-work/codegen_call.o: $(wildcard src/*_method_names.inc)
SPINEL_OBJ  = build/csrc/node_table.o build/csrc/types.o build/csrc/compiler.o \
               build/csrc/ffi_spec.o build/csrc/ct_value.o build/csrc/ct_eval.o build/csrc/analyze_ct.o \
               build/csrc/analyze.o build/csrc/analyze_util.o build/csrc/analyze_infer.o build/csrc/analyze_infer_recv.o \
               build/csrc/analyze_cext.o build/csrc/analyze_scope.o build/csrc/analyze_pass.o build/csrc/analyze_desugar.o build/csrc/analyze_nil.o build/csrc/analyze_raise.o build/csrc/analyze_cls.o build/csrc/analyze_arm.o build/csrc/analyze_const.o build/csrc/analyze_program.o build/csrc/analyze_elab.o build/csrc/analyze_lower.o build/csrc/analyze_share.o build/csrc/repr.o build/csrc/holder.o build/csrc/codegen.o build/csrc/codegen_util.o build/csrc/ty_traits_check.o \
               build/csrc/codegen_fold.o build/csrc/codegen_call.o build/csrc/codegen_call_poly.o build/csrc/codegen_call_method.o build/csrc/codegen_call_io.o build/csrc/codegen_call_kernel.o build/csrc/codegen_call_exception.o build/csrc/codegen_call_module.o build/csrc/codegen_call_string.o build/csrc/codegen_call_class.o build/csrc/codegen_call_operator.o build/csrc/codegen_call_object.o build/csrc/codegen_ops.o build/csrc/codegen_call_concurrency.o build/csrc/codegen_call_numeric.o build/csrc/codegen_call_hash.o build/csrc/codegen_call_array.o build/csrc/codegen_view.o build/csrc/builtin_ops.o build/csrc/builtin_names.o build/csrc/codegen_call_recv.o build/csrc/codegen_iter.o build/csrc/call_plan.o build/csrc/value_pos.o build/csrc/implied_calls.o build/csrc/implicit_calls.o build/csrc/codegen_poly_plan.o build/csrc/codegen_str.o \
               build/csrc/codegen_expr.o build/csrc/codegen_stmt.o build/csrc/csplit.o build/csrc/main.o
# The decision registry (--decisions, --decisions-log; `make decisions-test`).
SPINEL_HDRS += src/decide.h
SPINEL_OBJ  += build/csrc/decide.o
# --method-table-check: the reads of the method tables made outside call_target.
SPINEL_HDRS += src/method_table_check.h
SPINEL_OBJ  += build/csrc/method_table_check.o
# The operand-order record (order_plan.c; --dump-order).
SPINEL_HDRS += src/order_plan.h
SPINEL_OBJ  += build/csrc/order_plan.o
# --incremental: the hashes that name a unit and key its cached object.
SPINEL_HDRS += src/sha256.h
SPINEL_OBJ  += build/csrc/sha256.o
# --incremental's native step: preprocess, split into units, build.
SPINEL_HDRS += src/unit_cache.h src/pre_const.h
SPINEL_OBJ  += build/csrc/unit_cache.o build/csrc/pre_const.o

build/csrc:
	@mkdir -p build/csrc

# -Werror=return-type: a compiler function that falls off its end returns
# garbage under -O2, and the CFLAGS this is built with may turn the warning
# off (-Wno-all); a moved rule once lost its last return this way.
# -Werror=implicit-function-declaration: -Wno-all also silences the
# diagnostic for a call no included header declares. Such a call compiles
# as `int f()`, which cuts a pointer result and is a signature mismatch at a
# wasm link; calls like this came back within weeks of #10241 declaring
# them all. The rules below for spinel_parse.c, rbs_map.c and
# re_lit_check.c carry it too.
build/csrc/%.o: src/%.c $(SPINEL_HDRS) | build/csrc
	$(CC) $(CFLAGS) -Werror=return-type -Werror=implicit-function-declaration -Isrc -Ibuild/csrc -c $< -o $@

# Build revision, embedded in `spinel --version` (and spin's probe records).
# cmp-guarded so only a HEAD move recompiles main.o, not every build.
# The tmp name carries the PID: gate runs test/bench/optcarrot as parallel
# sub-makes, each re-evaluating this FORCE target -- a shared tmp name races
# (one job's rm strands the other's mv mid-flight).
# SPINEL_RELEASE is the release this build belongs to, read from the nearest
# tag: "2026.09.08" when HEAD is the release, "2026.09.08+12" when it is twelve
# commits past it, "unreleased" before the first tag. The --match patterns ARE
# the format rule -- a tag shaped any other way is not a release, and is
# ignored here rather than breaking anyone's build. The revision is git's own
# short form (unique in the repository, seven digits at least): it is what
# identifies a build (two builds of one release share a name and differ
# here), and tools/spin.rb reads it from the parentheses of `spinel --version`
# for the toolchain key its probe records are stored under.
# A source archive from `make dist` carries no .git: it records the revision
# and release it was cut from in .spinel-dist, and a build from it reads them
# there so its `spinel --version` names the build it is.
build/csrc/spinel_rev.h: FORCE | build/csrc
	@r=$$(git rev-parse --short HEAD 2>/dev/null); \
	d=$$(git describe --tags --match '[0-9][0-9][0-9][0-9].[0-9][0-9].[0-9][0-9]' \
	       --match '[0-9][0-9][0-9][0-9].[0-9][0-9].[0-9][0-9].[0-9]*' 2>/dev/null); \
	if [ -z "$$r" ] && [ -f .spinel-dist ]; then r=$$(sed -n 1p .spinel-dist); d=$$(sed -n 2p .spinel-dist); fi; \
	[ -n "$$r" ] || r=unknown; \
	case "$$d" in \
	  "") d=unreleased ;; \
	  *-*-g*) d="$${d%-*-g*}+$$(echo "$$d" | sed 's/.*-\([0-9][0-9]*\)-g[0-9a-f]*$$/\1/')" ;; \
	esac; \
	t=$@.tmp.$$$$; \
	{ echo "#define SPINEL_BUILD_REV \"$$r\""; \
	  echo "#define SPINEL_RELEASE \"$$d\""; \
	  echo "#define SPINEL_OPENSSL_LIBDIR \"$(SPINEL_OPENSSL_LIBDIR)\""; } > $$t; \
	if cmp -s $$t $@; then rm -f $$t; else mv $$t $@; fi

build/csrc/main.o: build/csrc/spinel_rev.h

# The names a top-level Ruby method must not take: every first segment of an
# sp_* identifier the runtime owns. Hand-keeping this list is what let `def gcd`
# and `def gets` collide with sp_gcd / sp_gets -- the set is a fact about the
# runtime sources, so read it from them. Deliberately over-inclusive: an extra
# name only means one more method carries the rb_ infix, while a missing one is
# a C redeclaration in generated code. `rb` itself is in so a user `def rb_x`
# cannot land on the same symbol as an infixed `def x`. cmp-guarded like
# spinel_rev.h, so only a real change recompiles.
SP_RT_NAME_SRC = $(wildcard lib/*.h lib/*.c packages/*/*.h packages/*/*.c)

# sp_poly_responds_builtin's Array/Hash/String/Integer/Float reflection
# tables, from src/builtin_ops.c's bop_rows (tools/gen_respond_to_tables.rb
# has the full story). cmp-guarded like sp_rt_names.h, so a
# content-identical regeneration does not touch the .h's mtime and does
# not force a PCH rebuild it doesn't need. src/builtin_zero_ops.inc is a
# prerequisite too: tools/builtin_row_gen.rb (the generator's own
# dependency) parses TY_STRING rows out of it, so a String-only edit
# there must also trigger regeneration.
#
# `|| { rm -f $$t; exit 1; }` on the ruby invocation is load-bearing, not
# defensive boilerplate: the generator's self-checks (check_proc_coverage
# and friends) can legitimately fail closed with no output at all. Without
# this, a failing run still produces an empty $$t, `cmp -s` sees it differ
# from the last good header, and the final `mv` -- which make takes as
# this recipe's exit status -- replaces that good header with the empty
# one while reporting success, discarding the generator's actual error
# message. The empty header does eventually break the C compile that
# includes it, but as a confusing, unrelated-looking error, and a second
# `make` run regenerates the same empty file (cmp now matches empty-to-
# empty) and "succeeds" again, forever hiding the real GenError.
lib/spinel_rt_responds_generated.h: src/builtin_ops.c src/builtin_zero_ops.inc src/core_class_methods.inc tools/gen_respond_to_tables.rb tools/builtin_row_gen.rb lib/sp_poly_cold.c
	@t=$@.tmp.$$$$; \
	ruby tools/gen_respond_to_tables.rb > $$t || { rm -f $$t; exit 1; }; \
	if cmp -s $$t $@; then rm -f $$t; else mv $$t $@; fi

# lib/spinel_rt_responds_generated.h is an explicit prerequisite (not just
# part of $(SP_RT_NAME_SRC)'s wildcard) because make caches a directory's
# wildcard() listing for the life of this invocation: on a from-clean build
# this header does not exist yet when $(SP_RT_NAME_SRC) is first expanded, and
# that stale listing would persist even after the header is generated. The
# recipe below re-globs with the shell instead of reusing $(SP_RT_NAME_SRC),
# so it always sees the header once this prerequisite has built it.
build/csrc/sp_rt_names.h: lib/spinel_rt_responds_generated.h $(SP_RT_NAME_SRC) | build/csrc
	@t=$@.tmp.$$$$; \
	src="$$(echo lib/*.h lib/*.c packages/*/*.h packages/*/*.c)"; \
	{ echo "/* generated from the runtime sources; see the Makefile rule */"; \
	  echo "static const char *const SP_RT_PREFIXES[] = {"; \
	  { grep -hoE '\bsp_[a-z][a-z0-9_]*' $$src 2>/dev/null \
    | sed 's/^sp_//' | cut -d_ -f1 | grep -v '^cext$$'; echo rb; } \
	    | sort -u | sed 's/.*/  "&",/'; \
	  echo "  NULL"; echo "};"; } > $$t; \
	if cmp -s $$t $@; then rm -f $$t; else mv $$t $@; fi

build/csrc/codegen_util.o: build/csrc/sp_rt_names.h

FORCE:

build/csrc/sp_parse_lib.o: src/spinel_parse.c src/prism_eval.c src/sp_snippet.c src/ct_value.h src/pre_const.h src/inline_rbs.c src/rbs_map.h src/node_table.h src/types.h $(PRISM_LIB) $(PLATFORM_HDRS) | build/csrc
	$(CC) $(CFLAGS) -Werror=implicit-function-declaration -I$(PRISM_INC) $(INLINE_RBS_CFLAGS) -c src/spinel_parse.c -o $@
build/csrc/rbs_map.o: src/rbs_map.c src/rbs_map.h lib/sp_builtin_classes.h $(PLATFORM_HDRS) | build/csrc
	$(CC) -c $(CFLAGS) -Werror=implicit-function-declaration -I$(RBS_INC) src/rbs_map.c -o $@

# Exercise the fallback even when vendor/rbs is present, without replacing
# the parser object used by the ordinary compiler.
SPINEL_NO_RBS = build/spinel-no-rbs
build/csrc/sp_parse_no_rbs.o: src/spinel_parse.c src/prism_eval.c src/sp_snippet.c src/ct_value.h src/pre_const.h src/node_table.h src/types.h $(PRISM_LIB) $(PLATFORM_HDRS) | build/csrc
	$(CC) $(CFLAGS) -Werror=implicit-function-declaration -I$(PRISM_INC) -U SPINEL_INLINE_RBS -c src/spinel_parse.c -o $@

# The compiler links the regexp engine so it can compile a literal at build
# time and refuse one the engine cannot read, where it used to reach the
# engine only at the built program's startup. src/re_lit_check.c is the seam
# (and carries the sp_sprintf the engine's object file references).
# the regexp engine is mruby-regexp as mruby carries it; shim/ answers its
# mruby API and re_spinel.c is spinel's side of it
RE_HDRS = $(wildcard lib/regexp/*.h lib/regexp/*.inc lib/regexp/shim/*.h lib/regexp/shim/mruby/*.h)
build/csrc/re_lit_check.o: src/re_lit_check.c $(RE_HDRS) | build/csrc
	$(CC) $(CFLAGS) -Werror=implicit-function-declaration -Ilib/regexp -Ilib/regexp/shim -c src/re_lit_check.c -o $@

# Defined HERE, above the first rule that names it. GNU make expands a rule's
# prerequisites when the rule is READ, so with this further down the file the
# $(RE_OBJ) below expanded to nothing: `make bin/spinel` linked whatever
# regexp objects happened to be on disk and never rebuilt a stale one. The
# recipe's own $(RE_OBJ) expands at run time, so the link named the right
# files -- which is what made it look like the compiler was ignoring an edit.
RE_SRC = lib/regexp/re_compile.c lib/regexp/re_exec.c lib/regexp/re_utf8.c lib/regexp/unicase.c lib/regexp/re_spinel.c
RE_OBJ = $(patsubst lib/regexp/%.c,build/regexp/%.o,$(RE_SRC))

$(SPINEL_NO_RBS): $(SPINEL_OBJ) build/csrc/sp_parse_no_rbs.o build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(PLATFORM_OBJ)
	$(CC) $(CFLAGS) $(SPINEL_OBJ) build/csrc/sp_parse_no_rbs.o build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(PLATFORM_OBJ) $(PLATFORM_LIBS) -lm $(LDFLAGS) $(SPINEL_LDFLAGS) -o $@

$(SPINEL): $(SPINEL_OBJ) build/csrc/sp_parse_lib.o build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(INLINE_RBS_LIBS) $(PLATFORM_OBJ)
	@mkdir -p bin
	$(CC) $(CFLAGS) $(SPINEL_OBJ) build/csrc/sp_parse_lib.o build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(INLINE_RBS_LIBS) $(PLATFORM_OBJ) $(PLATFORM_LIBS) -lm $(LDFLAGS) $(SPINEL_LDFLAGS) -o $@
	@# Dev convenience: a repo-root `./spinel` pointing at the built binary
	@# (the installed command is `spinel` too). Best-effort; gitignored.
	@ln -sf $@ spinel 2>/dev/null || cp $@ spinel 2>/dev/null || true

# The compiler again with SP_WORK_COUNT: every node access counts one unit and
# the total is printed at exit (see NT_WORK in src/node_table.h). Only the
# scaling test uses it; -O1 because the count does not depend on optimization.
SPINEL_WORK = build/spinel-work
SPINEL_WORK_OBJ = $(patsubst build/csrc/%.o,build/csrc-work/%.o,$(SPINEL_OBJ))
build/csrc-work/%.o: src/%.c $(SPINEL_HDRS) | build/csrc
	@mkdir -p build/csrc-work
	$(CC) $(CFLAGS) -O1 -DSP_WORK_COUNT -Isrc -Ibuild/csrc -c $< -o $@
# the generated headers, as for the plain objects above: without the second,
# `make build/spinel-work` (or `make scale-test`) in a fresh tree compiled
# codegen_util.c before sp_rt_names.h existed and stopped
build/csrc-work/main.o: build/csrc/spinel_rev.h
build/csrc-work/codegen_util.o: build/csrc/sp_rt_names.h
$(SPINEL_WORK): $(SPINEL_WORK_OBJ) build/csrc/sp_parse_lib.o build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(INLINE_RBS_LIBS)
	$(CC) $(CFLAGS) $(SPINEL_WORK_OBJ) build/csrc/sp_parse_lib.o build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(INLINE_RBS_LIBS) $(PLATFORM_LIBS) -lm $(LDFLAGS) -o $@

# The compiler again with SP_EMIT_TRACE and -finstrument-functions, for
# tools/emit_trace.rb: the C compiler calls a hook at every function entry and
# exit of src/, and src/emit_trace.c (compiled only here) writes them to the
# file SPINEL_EMIT_TRACE names, with a marker for each call and statement the
# code generator starts. The tool prints which emitters produced a call's C
# and which arm of emit_call_body's chain took it. The parser's side, prism
# and the regexp engine are linked as they are. Not built by default: the
# hooks make it several times slower, so it is for looking at one program.
SPINEL_TRACE = build/spinel-trace
SPINEL_TRACE_OBJ = $(patsubst build/csrc/%.o,build/csrc-trace/%.o,$(SPINEL_OBJ)) build/csrc-trace/emit_trace.o
build/csrc-trace/%.o: src/%.c $(SPINEL_HDRS) | build/csrc
	@mkdir -p build/csrc-trace
	$(CC) $(CFLAGS) -O1 -finstrument-functions -DSP_EMIT_TRACE -Isrc -Ibuild/csrc -c $< -o $@
build/csrc-trace/main.o: build/csrc/spinel_rev.h
build/csrc-trace/codegen_util.o: build/csrc/sp_rt_names.h
build/csrc-trace/analyze_desugar.o build/csrc-trace/codegen_call.o: $(wildcard src/*_method_names.inc)
# backtrace(3) is libexecinfo's on the BSDs (not for a Windows target, common.mk's test), for a link
# of the runtime archive outside bin/spinel (add_host_libs adds it there)
HOST_UNAME := $(shell uname -s)
PLATFORM_LIBS += $(if $(filter Windows_NT,$(OS))$(findstring -w64-mingw32-,$(CC)),,$(if $(filter FreeBSD NetBSD OpenBSD,$(HOST_UNAME)),-lexecinfo))
# dladdr is libdl's before glibc 2.34
SPINEL_TRACE_LIBS = $(if $(filter Linux,$(shell uname -s)),-ldl)
$(SPINEL_TRACE): $(SPINEL_TRACE_OBJ) build/csrc/sp_parse_lib.o build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(INLINE_RBS_LIBS) $(PLATFORM_OBJ)
	$(CC) $(CFLAGS) $(SPINEL_TRACE_OBJ) build/csrc/sp_parse_lib.o build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(INLINE_RBS_LIBS) $(PLATFORM_OBJ) $(PLATFORM_LIBS) -lm $(LDFLAGS) $(SPINEL_LDFLAGS) $(SPINEL_TRACE_LIBS) -o $@

# Keeps the trace build working: test/emit-trace/calls.rb holds two calls
# whose arms are not about to move, a typed Array's push and an Integer +,
# and the tool has to name each. Its --analysis has to show that + get its
# type with infer_universal_call the last rule called, its nil fact and its
# class set. The line's other nodes (the local it reads, the 2, the write)
# have the same facts, so those are looked for in the + node's section only:
# the sections are paragraphs, each headed by its node. Not a leg of
# `make test` or the gate.
.PHONY: emit-trace-test
emit-trace-test: $(SPINEL_TRACE)
	@fail=0; \
	has() { out=$$(ruby tools/emit_trace.rb test/emit-trace/calls.rb $$1) && printf '%s\n' "$$out" | grep -Eq "$$2" || \
	  { echo "emit-trace-test: FAIL (line $$1: $$3)"; fail=1; }; }; \
	fact() { out=$$(ruby tools/emit_trace.rb --analysis test/emit-trace/calls.rb 7) && printf '%s\n' "$$out" | \
	  awk 'BEGIN { RS = "" } index($$0, "test/emit-trace/calls.rb:7:5  +  ") == 1' | grep -Eq "$$1" || \
	  { echo "emit-trace-test: FAIL (line 7: $$2)"; fail=1; }; }; \
	has 5 "^ +emit_call_append_arms +<- took the call$$" "emit_call_append_arms did not take the call"; \
	has 7 "^ +emit_array_arith_call +<- took the call$$" "emit_array_arith_call did not take the call"; \
	has 10 ":10:3  tail ReturnNode " "the method's last statement has no tree"; \
	fact "^  type: unknown -> int$$" "the analysis shows no type for the +"; \
	fact "^ +infer_universal_call +<- last rule called$$" "the analysis does not mark infer_universal_call for the +"; \
	fact "^  nil fact: not nil$$" "the analysis shows no nil fact for the +"; \
	fact "^  class set: no class" "the analysis shows no class set for the +"; \
	[ $$fail = 0 ] && echo "emit-trace-test: OK (3 lines, and the analysis of one)"

# The compiler again under AddressSanitizer and UndefinedBehaviorSanitizer,
# for `make san-check` (tools/san_check.sh): every program of the corpus
# compiled to C by it, and a report from either sanitizer fails. A memo that
# still points into a table a pass has since edited reads freed memory and
# the compile finishes all the same, so no test sees it; here it stops. The
# parser's side (spinel_parse.c) is instrumented too; prism and
# the regexp engine are linked as they are. Not built by default and not a
# gate leg: the build takes minutes and so does the pass.
SPINEL_SAN = build/spinel-san
SAN_FLAGS = -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined
SPINEL_SAN_OBJ = $(patsubst build/csrc/%.o,build/csrc-san/%.o,$(SPINEL_OBJ))
build/csrc-san/%.o: src/%.c $(SPINEL_HDRS) | build/csrc
	@mkdir -p build/csrc-san
	$(CC) $(CFLAGS) $(SAN_FLAGS) -Isrc -Ibuild/csrc -c $< -o $@
build/csrc-san/main.o: build/csrc/spinel_rev.h
build/csrc-san/codegen_util.o: build/csrc/sp_rt_names.h
build/csrc-san/sp_parse_lib.o: src/spinel_parse.c src/prism_eval.c src/sp_snippet.c src/ct_value.h src/pre_const.h src/inline_rbs.c src/rbs_map.h src/node_table.h src/types.h $(PRISM_LIB) | build/csrc
	@mkdir -p build/csrc-san
	$(CC) $(CFLAGS) $(SAN_FLAGS) -I$(PRISM_INC) $(INLINE_RBS_CFLAGS) -c src/spinel_parse.c -o $@
$(SPINEL_SAN): $(SPINEL_SAN_OBJ) build/csrc-san/sp_parse_lib.o build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(INLINE_RBS_LIBS)
	$(CC) $(CFLAGS) $(SAN_FLAGS) $(SPINEL_SAN_OBJ) build/csrc-san/sp_parse_lib.o build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(INLINE_RBS_LIBS) $(PLATFORM_LIBS) -lm $(LDFLAGS) -o $@

.PHONY: san-check
san-check: $(SPINEL_SAN)
	@tools/san_check.sh

# Wrapper around the system `timeout` that always returns GNU coreutils'
# exit code (124 on timeout), regardless of which `timeout` is on PATH.
# The bench target keys on 124 to mark a run as SKIP; busybox uses 143
# and BSDs use 399, which would be misclassified. Built once from C. The
# limit counts the command's CPU time, with a backstop on the clock six times
# longer: a loaded machine slows a correct program down without making it a
# runaway (scripts/spinel-timeout.c has the reasoning).
SPINEL_TIMEOUT_SRC ?= scripts/spinel-timeout.c
# Parallel sub-makes can both rebuild it while another leg runs it. Link in
# a PID-specific directory, then rename: a reader always gets a complete
# binary. The binary keeps its own name there, because the macOS linker
# writes the output's name into the binary (its code signature's
# identifier), and the gate's result cache hashes this binary: a PID in the
# name made every build differ, so no cached result matched after a rebuild
# or in another checkout.
$(SPINEL_TIMEOUT): $(SPINEL_TIMEOUT_SRC)
	@mkdir -p $(@D)
	d=$@.tmp.$$$$; trap 'rm -rf $$d' 0; mkdir $$d && \
	$(CC) $(CFLAGS) $< $(SPINEL_TIMEOUT_LDFLAGS) -o $$d/$(@F) && mv $$d/$(@F) $@

# ---- RBS extractor ----
# Reads sig/**/*.rbs, emits the seed-file format spinel_analyze consumes
# when invoked with `spinel --rbs DIR`.

ifeq ($(wildcard $(RBS_INC)/rbs/parser.h),)
rbs_extract: rbs-missing
rbs-missing:
	@echo "Error: rbs C parser not found at $(RBS_INC)/rbs/parser.h."; \
	 echo "  Run 'make deps' to fetch it from rubygems.org into vendor/rbs."; \
	 exit 1
else
rbs_extract: $(RBS_EXTRACT_BIN)

$(RBS_EXTRACT_BIN): tools/spinel_rbs_extract.c build/csrc/rbs_map.o $(RBS_LIB) $(PLATFORM_OBJ)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -I$(RBS_INC) -Isrc tools/spinel_rbs_extract.c build/csrc/rbs_map.o $(RBS_LIB) $(PLATFORM_OBJ) $(PLATFORM_LIBS) -o $@
endif

# ---- Runtime library (regexp + bigint + …) ----

# RE_CASE_FLAGS: the Unicode tables the regexp engine carries. Either of
# -DRE_NO_UNICODE_CASE and -DRE_NO_UNICODE_CTYPE is mruby's MRB_USE_ASCII_CTYPE
# build (lib/regexp/shim/mruby.h): ASCII-only /i folding, POSIX brackets and
# word boundaries, without the case, type and property tables (a category or
# an emoji property is then refused).
RE_CASE_FLAGS ?=

build/regexp/%.o: lib/regexp/%.c $(RE_HDRS)
	@mkdir -p build/regexp
	$(CC) -c $(COPT) $(SEC_FLAGS) $(RE_CASE_FLAGS) -Ilib/regexp -Ilib/regexp/shim $< -o $@

# lib/spinel_rt_responds_generated.h is a plain filename here, not part of
# the $(wildcard ...) above: on a from-clean build it does not exist yet
# when $(RT_HDRS) is first expanded, and make caches that directory
# listing for the rest of this invocation, so the wildcard would never
# pick it up even after its own rule generates it later in the same run.
# Every rule below that lists $(RT_HDRS) compiles a .c file that
# transitively includes lib/spinel_rt.h, which #includes this header, so
# without this every one of them races the generator under -j$(nproc) on
# a fresh checkout (observed in CI: build/sp_poly_cold.o losing that race
# with "fatal error: spinel_rt_responds_generated.h: No such file or
# directory"). A plain filename here is looked up as a real prerequisite
# with its own rule, not a wildcard scan, so it is immune to the caching
# above and make schedules its generation before any of these rules runs.
RT_HDRS = $(wildcard lib/*.h lib/*.inc lib/regexp/*.h lib/regexp/*.inc lib/regexp/shim/*.h lib/regexp/shim/mruby/*.h) $(PLATFORM_HDRS) lib/spinel_rt_responds_generated.h

# One rule for every lib/*.c object. The per-object header lists here used to be
# written by hand and had drifted: build/sp_array.o never named lib/sp_str.h,
# though sp_array.h includes it, so an edit to sp_str.h left a stale sp_array.o
# in the archive while the generated TU -- which includes the header directly --
# picked the change up. The two halves of one program then disagreed about an
# inline function and nothing said so. The threaded variant below already
# depended on the whole header set; this is the same answer for this half.
build/%.o: lib/%.c $(RT_HDRS)
	@mkdir -p build
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) -Ilib $< -o $@


# Bundled carried-C spin packages (Path B): compiled standalone, NOT into the
# runtime archive, and linked on demand only when the program requires them
# (native_obj markers -> src/main.c). Package C compiles against the stable
# spinel/runtime.h ABI (-Ilib) plus its own package headers. BUNDLED_NATIVE_OBJS
# is defined near the top (before `all`, whose prereqs expand at parse time).
packages/json/sp_json.o: packages/json/sp_json.c packages/json/sp_json.h \
                         lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) -Ilib -Ipackages/json packages/json/sp_json.c -o $@
packages/json/sp_json_mt.o: packages/json/sp_json.c packages/json/sp_json.h \
                            lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(PKG_MT_FLAGS) -Ilib -Ipackages/json packages/json/sp_json.c -o $@

# openssl is glue over the SYSTEM libssl, so unlike the other package C it is
# built only when the headers are installed: OPENSSL_AVAILABLE probes for
# <openssl/ssl.h> and the object drops out of BUNDLED_NATIVE_OBJS when it is
# missing, leaving `require "openssl"` an unsatisfiable require rather than a
# link error. -lssl/-lcrypto reach the link line through openssl.rb's ffi_lib,
# which is parsed only when a program requires it.
packages/openssl/sp_openssl.o: packages/openssl/sp_openssl.c packages/openssl/sp_asn1.h \
                               lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(OPENSSL_CPPFLAGS) -Ilib -Ipackages/openssl packages/openssl/sp_openssl.c -o $@
packages/openssl/sp_openssl_mt.o: packages/openssl/sp_openssl.c packages/openssl/sp_asn1.h \
                                  lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(PKG_MT_FLAGS) $(OPENSSL_CPPFLAGS) -Ilib -Ipackages/openssl packages/openssl/sp_openssl.c -o $@

packages/ffi/sp_ffi.o: packages/ffi/sp_ffi.c \
                       lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(LIBFFI_CPPFLAGS) -Ilib -Ipackages/ffi packages/ffi/sp_ffi.c -o $@
packages/ffi/sp_ffi_mt.o: packages/ffi/sp_ffi.c \
                          lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(PKG_MT_FLAGS) $(LIBFFI_CPPFLAGS) -Ilib -Ipackages/ffi packages/ffi/sp_ffi.c -o $@

# stringio is a native-bound spin package (Path B typed object): the struct,
# every method, and the header live in the package; the compiler knows it only
# through the native_* declarations in stringio.rb.
packages/stringio/sp_stringio.o: packages/stringio/sp_stringio.c packages/stringio/sp_stringio.h \
                                 lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) -Ilib -Ipackages/stringio packages/stringio/sp_stringio.c -o $@
packages/stringio/sp_stringio_mt.o: packages/stringio/sp_stringio.c packages/stringio/sp_stringio.h \
                                    lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(PKG_MT_FLAGS) -Ilib -Ipackages/stringio packages/stringio/sp_stringio.c -o $@

# strscan is likewise a native-bound spin package; its regex matching links
# against the runtime archive's re_exec (a forward extern in the package C).
packages/strscan/sp_strscan.o: packages/strscan/sp_strscan.c \
                               lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) -Ilib packages/strscan/sp_strscan.c -o $@
packages/strscan/sp_strscan_mt.o: packages/strscan/sp_strscan.c \
                                  lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(PKG_MT_FLAGS) -Ilib packages/strscan/sp_strscan.c -o $@

# base64 carries its whole implementation; digest carries none (it binds the
# runtime's vendored sp_crypto symbols and has no object of its own).
packages/base64/sp_base64.o: packages/base64/sp_base64.c \
                             lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) -Ilib packages/base64/sp_base64.c -o $@
packages/base64/sp_base64_mt.o: packages/base64/sp_base64.c \
                                lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(PKG_MT_FLAGS) -Ilib packages/base64/sp_base64.c -o $@

# tmpdir: Dir.tmpdir and Dir.mktmpdir, the system temp directory and a
# unique-directory creator. Pure C, no struct.
packages/tmpdir/sp_tmpdir.o: packages/tmpdir/sp_tmpdir.c \
                             lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) -Ilib packages/tmpdir/sp_tmpdir.c -o $@
packages/tmpdir/sp_tmpdir_mt.o: packages/tmpdir/sp_tmpdir.c \
                                lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(PKG_MT_FLAGS) -Ilib packages/tmpdir/sp_tmpdir.c -o $@

# etc: the user and group databases, each entry as one string the Ruby
# splits. Pure C, no struct.
packages/etc/sp_etc.o: packages/etc/sp_etc.c \
                       lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) -Ilib packages/etc/sp_etc.c -o $@
packages/etc/sp_etc_mt.o: packages/etc/sp_etc.c \
                          lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(PKG_MT_FLAGS) -Ilib packages/etc/sp_etc.c -o $@

# syslog: the four calls of syslog(3) and the LOG_ constants of the
# platform. Pure C, no struct.
packages/syslog/sp_syslog.o: packages/syslog/sp_syslog.c \
                             lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) -Ilib packages/syslog/sp_syslog.c -o $@
packages/syslog/sp_syslog_mt.o: packages/syslog/sp_syslog.c \
                                lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(PKG_MT_FLAGS) -Ilib packages/syslog/sp_syslog.c -o $@

# pty: PTY.spawn, a child on a new pseudo-terminal (posix_openpt + fork).
# Pure C over libc; no wasm32-wasi object, since WASI has no fork.
packages/pty/sp_pty.o: packages/pty/sp_pty.c \
                       lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) -Ilib packages/pty/sp_pty.c -o $@
packages/pty/sp_pty_mt.o: packages/pty/sp_pty.c \
                          lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(PKG_MT_FLAGS) -Ilib packages/pty/sp_pty.c -o $@

# zlib: DEFLATE, zlib and gzip in the package's own C. No system libz and so
# no availability probe: a host with libz.so.1 and no zlib.h -- an ordinary
# box without the -dev package -- would drop the package and give a green
# `make test` that never ran it. Pure C, no struct.
packages/zlib/sp_zlib.o: packages/zlib/sp_zlib.c \
                         lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) -Ilib packages/zlib/sp_zlib.c -o $@
packages/zlib/sp_zlib_mt.o: packages/zlib/sp_zlib.c \
                            lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(PKG_MT_FLAGS) -Ilib packages/zlib/sp_zlib.c -o $@

build/sp_cold.o: lib/sp_cold.c $(RT_HDRS)
	@mkdir -p build
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) -Ilib -Ilib/regexp -Ilib/regexp/shim lib/sp_cold.c -o build/sp_cold.o

SP_RT_LIB = lib/libspinel_rt.a

RT_MEMBERS = sp_bigint sp_crypto sp_pack sp_time sp_core sp_net sp_system sp_gc sp_slab sp_alloc sp_dtoa sp_marshal sp_format sp_string sp_inspect sp_poly_cold sp_array sp_str sp_str_cold sp_str_crypt sp_hash sp_proc sp_exc sp_re sp_random sp_fiber sp_sched sp_io sp_iobuffer sp_cold sp_enum_str sp_process sp_process_status sp_rtclass

# Opt-in runtime for carried C extensions. The regular archive has no hook
# branches or extension state, preserving its instruction stream.
.PHONY: cext-runtime cext-gc-test
cext-runtime: lib/libspinel_cext_rt.a
build/cext/sp_gc.o: lib/sp_gc.c $(RT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) $(SEC_FLAGS) -DSP_CEXT -Ilib $< -o $@
build/cext/sp_cext.o: lib/sp_cext.c lib/sp_cext.h include/ruby.h $(RT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) $(SEC_FLAGS) -DSP_CEXT -Iinclude -Ilib $< -o $@
build/cext/sp_poly_cold.o: lib/sp_poly_cold.c $(RT_HDRS) include/ruby.h
	@mkdir -p $(@D)
	$(CC) -c $(COPT) $(SEC_FLAGS) -DSP_CEXT -Iinclude -Ilib $< -o $@

build/cext/sp_cext_bridge.o: lib/sp_cext_bridge.c lib/sp_cext.h include/ruby.h $(RT_HDRS)
	@mkdir -p build/cext
	$(CC) -c $(COPT) $(SEC_FLAGS) -DSP_CEXT -Iinclude -Ilib $< -o $@

build/cext/sp_cext_thread.o: lib/sp_cext_thread.c lib/sp_cext.h include/ruby.h include/ruby/thread.h $(RT_HDRS)
	@mkdir -p build/cext
	$(CC) -c $(COPT) $(SEC_FLAGS) -DSP_CEXT -Iinclude -Ilib $< -o $@

build/cext/sp_cext_exc.o: lib/sp_cext_exc.c lib/sp_cext.h include/ruby.h $(RT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) $(SEC_FLAGS) -DSP_CEXT -Iinclude -Ilib $< -o $@
build/cext/sp_exc.o: lib/sp_exc.c $(RT_HDRS) include/ruby.h
	@mkdir -p $(@D)
	$(CC) -c $(COPT) $(SEC_FLAGS) -DSP_CEXT -Iinclude -Ilib $< -o $@
lib/libspinel_cext_rt.a: $(RE_OBJ) $(addprefix build/,$(addsuffix .o,$(filter-out sp_gc sp_exc sp_poly_cold,$(RT_MEMBERS)))) build/cext/sp_poly_cold.o build/cext/sp_gc.o build/cext/sp_exc.o build/cext/sp_cext.o build/cext/sp_cext_exc.o build/cext/sp_cext_bridge.o build/cext/sp_cext_thread.o $(PLATFORM_OBJ)
	@rm -f $@
	$(AR_DET) ar rcs $@ $^
cext-gc-test: lib/libspinel_cext_rt.a
	$(CC) -O1 -g -DSP_CEXT -Iinclude -Ilib test/cext/handles.c $< $(LDFLAGS) $(PLATFORM_LIBS) -lm -o build/cext/handles-test
	./build/cext/handles-test
	SPINEL_GC_MINOR=1 SPINEL_GC_VERIFY_GEN=1 ./build/cext/handles-test
	SPINEL_GC_SLAB=0 ./build/cext/handles-test
	SPINEL_GC_STRESS=1 ./build/cext/handles-test
# Step 4: standalone build-time recorder; no regular-runtime source changes.
.PHONY: cext-recorder cext-recorder-test cext-recorder-oracle
cext-recorder: lib/libspinel_cext_rec.a
build/cext/recorder.o: tools/cext/recorder.c tools/cext/recorder.h include/ruby.h include/ruby/thread.h include/ruby/spinel_record.h
	@mkdir -p build/cext
	$(CC) -std=c11 -O0 -DSP_CEXT_RECORDER -Iinclude -Itools/cext -c $< -o $@
lib/libspinel_cext_rec.a: build/cext/recorder.o
	$(AR_DET) $(AR) rcs $@ $<
cext-recorder-test:
	@CC="$(CC)" ruby test/cext/recorder-test.rb
# The extension builder (`spin` with [cext.*] recipes, a gem's extconf.rb run
# through the host CRuby): on demand, not a prerequisite of `make test`. It
# needs a CRuby whose RbConfig flags the builder knows, and the gate stays
# the weight it was. Run it when tools/cext-*.rb, tools/spin.rb or the
# extension runtime changes.
cext-build-test: bin/spin
	@CC="$(CC)" ruby test/cext/build-test.rb
	@CC="$(CC)" ruby test/cext/extconf-test.rb
	@CC="$(CC)" ruby test/cext/spin-build-test.rb
.PHONY: cext-build-test
cext-recorder-oracle:
	@CC="$(CC)" sh test/cext/recorder-oracle.sh

.PHONY: cext-exceptions-test cext-exceptions-oracle
cext-exceptions-oracle:
	@sh test/cext/exception-oracle.sh
build/cext/host.c: test/cext/host.rb $(SPINEL)
	@mkdir -p $(@D)
	$(SPINEL) -c --no-line-map $< -o $@
cext-exceptions-test: lib/libspinel_cext_rt.a build/cext/host.c
	$(CC) $(CFLAGS) -O1 -g -DSP_CEXT -Iinclude -Ilib test/cext/exceptions.c lib/libspinel_cext_rt.a $(LDFLAGS) $(PLATFORM_LIBS) -lm $(GC_FLAGS) -o build/cext/exceptions-test
	./build/cext/exceptions-test
	SPINEL_GC_STRESS=1 ./build/cext/exceptions-test
	@status=0; ./build/cext/exceptions-test fatal > build/cext/fatal.out 2> build/cext/fatal.err || status=$$?; \
	  test $$status = 1 && grep -qx 'fatal ensured' build/cext/fatal.out && grep -q 'fatal test' build/cext/fatal.err


$(SP_RT_LIB): $(RE_OBJ) $(addprefix build/,$(addsuffix .o,$(RT_MEMBERS))) $(PLATFORM_OBJ)
	$(AR_DET) ar rcs $@ $^

# ---- Threaded runtime variant (-DSP_THREADS) ----
# Same sources, compiled with -DSP_THREADS, linked when the program uses
# Thread/Mutex/Queue/... (see codegen's SPINEL_USES_THREADS marker and the
# archive selection in src/main.c). Phase 0 has no SP_THREADS #ifdefs yet, so it
# is functionally identical today; it is the linchpin for Phase 1 parallelism
# (per-worker __thread GC state, locks, real OS workers) without touching the
# byte-identical single-threaded path. -ftls-model=initial-exec keeps the
# eventual per-worker TLS reads a single segment-relative load.
SP_RT_MT_LIB = lib/libspinel_rt_mt.a
MT_DEF = -DSP_THREADS -ftls-model=initial-exec

# Specific rule before generic: GNU Make 3.81 (macOS system make) picks the
# first matching pattern rule, not the shortest-stem one (3.82+).
build/mt/regexp/%.o: lib/regexp/%.c $(RE_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) $(SEC_FLAGS) $(MT_DEF) -Ilib/regexp -Ilib/regexp/shim $< -o $@

build/mt/%.o: lib/%.c $(RT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(MT_DEF) -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@

RE_MT_OBJ = $(patsubst lib/regexp/%.c,build/mt/regexp/%.o,$(RE_SRC))

$(SP_RT_MT_LIB): $(RE_MT_OBJ) $(addprefix build/mt/,$(addsuffix .o,$(RT_MEMBERS))) $(PLATFORM_MT_OBJ)
	$(AR_DET) ar rcs $@ $^

# ---- Runtime variants for --gc=none (-DSP_GC_NONE) ----
# The same sources, compiled as the program's own TU is under --gc=none
# (src/codegen.c defines SP_GC_NONE there): the root macros in lib/sp_gc.h
# are empty, the write barrier is the store alone, and the allocators ask
# for no collection, since none runs. Linked when the C carries codegen's
# SPINEL_GC_NONE marker (src/main.c), one per threading variant; the C
# extension archives have no such variant. lib/sp_gc_none.c, in these
# archives only, defines the markers as nothing for an object built with
# the collector that links them (a package's native object) (#10699).
NOGC_DEF = -DSP_GC_NONE
SP_RT_NOGC_LIB = lib/libspinel_rt_nogc.a
SP_RT_MT_NOGC_LIB = lib/libspinel_rt_mt_nogc.a

build/nogc/regexp/%.o: lib/regexp/%.c $(RE_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) $(SEC_FLAGS) $(NOGC_DEF) -Ilib/regexp -Ilib/regexp/shim $< -o $@

build/nogc/%.o: lib/%.c $(RT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(NOGC_DEF) -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@

build/mt-nogc/regexp/%.o: lib/regexp/%.c $(RE_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) $(SEC_FLAGS) $(MT_DEF) $(NOGC_DEF) -Ilib/regexp -Ilib/regexp/shim $< -o $@

build/mt-nogc/%.o: lib/%.c $(RT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(MT_DEF) $(NOGC_DEF) -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@

$(SP_RT_NOGC_LIB): $(patsubst lib/regexp/%.c,build/nogc/regexp/%.o,$(RE_SRC)) $(addprefix build/nogc/,$(addsuffix .o,$(RT_MEMBERS) sp_gc_none)) $(PLATFORM_OBJ)
	$(AR_DET) ar rcs $@ $^

$(SP_RT_MT_NOGC_LIB): $(patsubst lib/regexp/%.c,build/mt-nogc/regexp/%.o,$(RE_SRC)) $(addprefix build/mt-nogc/,$(addsuffix .o,$(RT_MEMBERS) sp_gc_none)) $(PLATFORM_MT_OBJ)
	$(AR_DET) ar rcs $@ $^

# ---- --exceptions=abort runtime (-DSP_EXC_ABORT) ----
# A host program built with --exceptions=abort: no setjmp/longjmp, a raise
# prints `Class: message` and traps (lib/sp_exc.c). The report form
# (-DSP_EXC_ABORT_REPORT), linked for a --debug or -g build, gives the full
# uncaught report (backtrace, the exception's #message, at_exit) first.
SP_RT_NOEXC_LIB = lib/libspinel_rt_noexc.a
SP_RT_NOEXC_REPORT_LIB = lib/libspinel_rt_noexc_report.a
build/noexc/%.o: lib/%.c $(RT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) -DSP_EXC_ABORT -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@
build/noexc-report/%.o: lib/%.c $(RT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) -DSP_EXC_ABORT -DSP_EXC_ABORT_REPORT -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@
$(SP_RT_NOEXC_LIB): $(RE_OBJ) $(addprefix build/noexc/,$(addsuffix .o,$(RT_MEMBERS))) $(PLATFORM_OBJ)
	$(AR_DET) ar rcs $@ $^
$(SP_RT_NOEXC_REPORT_LIB): $(RE_OBJ) $(addprefix build/noexc-report/,$(addsuffix .o,$(RT_MEMBERS))) $(PLATFORM_OBJ)
	$(AR_DET) ar rcs $@ $^

# ---- Position-independent runtime (-fPIC) ----
# The same sources, compiled -fPIC, for a library (--ext-init/--ext-entry)
# a host loads as a shared object: a Python ctypes, Swift or C# host, or a
# C one through dlopen. The regular archive is built for an executable, and
# `cc -shared` refuses its relocations ("relocation R_X86_64_PC32 against
# symbol ... can not be used when making a shared object; recompile with
# -fPIC"). Opt-in, as the C extension runtime is: `make runtime-pic` builds
# it and the threaded one below.
SP_RT_PIC_LIB = lib/libspinel_rt_pic.a
PIC_DEF = -fPIC

build/pic/regexp/%.o: lib/regexp/%.c $(RE_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) $(SEC_FLAGS) $(RE_CASE_FLAGS) $(PIC_DEF) -Ilib/regexp -Ilib/regexp/shim $< -o $@

build/pic/%.o: lib/%.c $(RT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(PIC_DEF) -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@

$(SP_RT_PIC_LIB): $(patsubst lib/regexp/%.c,build/pic/regexp/%.o,$(RE_SRC)) $(addprefix build/pic/,$(addsuffix .o,$(RT_MEMBERS))) $(PLATFORM_OBJ)
	$(AR_DET) ar rcs $@ $^

.PHONY: runtime-pic
runtime-pic: $(SP_RT_PIC_LIB)

# The threaded runtime the same way, and a library that uses threads is
# compiled with -DSP_THREADS -fPIC to link it. Not -ftls-model=initial-exec,
# as MT_DEF has it: an object a host dlopens gets only the loader's small
# static TLS surplus for that model, and this runtime's TLS is about 600 KB
# a thread (sp_gc_roots alone is 512 KB). The general-dynamic model -fPIC
# implies costs a call to __tls_get_addr per function that reads TLS: an
# allocating entry ran about 25% more instructions than the same kernel in
# an executable. TLSDESC (-mtls-dialect=gnu2) ran more still on a module
# loaded with dlopen, and hidden TLS symbols saved 3%. MT_PIC_TLS passes a
# dialect of one's own.
SP_RT_MT_PIC_LIB = lib/libspinel_rt_mt_pic.a
MT_PIC_TLS ?=
MT_PIC_DEF = -DSP_THREADS -fPIC $(MT_PIC_TLS)

build/mt-pic/regexp/%.o: lib/regexp/%.c $(RE_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) $(SEC_FLAGS) $(RE_CASE_FLAGS) $(MT_PIC_DEF) -Ilib/regexp -Ilib/regexp/shim $< -o $@

build/mt-pic/%.o: lib/%.c $(RT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(MT_PIC_DEF) -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@

$(SP_RT_MT_PIC_LIB): $(patsubst lib/regexp/%.c,build/mt-pic/regexp/%.o,$(RE_SRC)) $(addprefix build/mt-pic/,$(addsuffix .o,$(RT_MEMBERS))) $(PLATFORM_MT_OBJ)
	$(AR_DET) ar rcs $@ $^

runtime-pic: $(SP_RT_MT_PIC_LIB)

# The bundled packages' objects the same two ways: a library that requires
# one names packages/<p>/sp_<p>.o in its C (SPINEL_LINK_OBJ), and a shared
# object links packages/<p>/sp_<p>_pic.o in its place, or sp_<p>_mt_pic.o
# when it uses threads. Each is compiled as the package's own rule compiles
# it (above), with the package's flags from PKG_PIC_FLAGS_<p>.
PKG_PIC_FLAGS_openssl = $(OPENSSL_CPPFLAGS)
PKG_PIC_FLAGS_ffi = $(LIBFFI_CPPFLAGS)
PKG_PIC_HDRS = lib/spinel/runtime.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
define PKG_PIC_RULES
packages/$(1)/sp_$(1)_pic.o: packages/$(1)/sp_$(1).c $$(wildcard packages/$(1)/*.h) $$(PKG_PIC_HDRS)
	$$(CC) -c $$(COPT) -Wno-all $$(SEC_FLAGS) $$(PIC_DEF) $$(PKG_PIC_FLAGS_$(1)) -Ilib -Ipackages/$(1) $$< -o $$@
packages/$(1)/sp_$(1)_mt_pic.o: packages/$(1)/sp_$(1).c $$(wildcard packages/$(1)/*.h) $$(PKG_PIC_HDRS)
	$$(CC) -c $$(COPT) -Wno-all $$(SEC_FLAGS) $$(MT_PIC_DEF) $$(PKG_PIC_FLAGS_$(1)) -Ilib -Ipackages/$(1) $$< -o $$@
endef
$(foreach p,$(patsubst packages/%/,%,$(dir $(BUNDLED_NATIVE_OBJS))),$(eval $(call PKG_PIC_RULES,$(p))))
BUNDLED_NATIVE_PIC_OBJS = $(BUNDLED_NATIVE_OBJS:.o=_pic.o)
BUNDLED_NATIVE_MT_PIC_OBJS = $(BUNDLED_NATIVE_OBJS:.o=_mt_pic.o)

runtime-pic: $(BUNDLED_NATIVE_PIC_OBJS) $(BUNDLED_NATIVE_MT_PIC_OBJS)

# ---- ThreadSanitizer build of the threaded runtime (Phase 1 validation) ----
# The gate links a threaded test against the mt archive, as the driver does,
# but uninstrumented, so a race shows only when it corrupts the output. This
# TSan-instrumented mt archive is the race-checking gate for the
# real-parallelism work: build a threaded program against it (see scripts/
# tsan-run.sh) and run -- TSan flags any data race on the shared GC heap, the
# thread registry, or the run queue. Not built by default (TSan slows the build
# and the binary); `make tsan-archive` on demand.
SP_RT_MT_TSAN_LIB = lib/libspinel_rt_mt_tsan.a
TSAN_DEF = $(MT_DEF) -fsanitize=thread -g

# Specific before generic, as in the mt pair above.
build/mt-tsan/regexp/%.o: lib/regexp/%.c $(RE_HDRS)
	@mkdir -p $(@D)
	$(CC) -c -O1 $(SEC_FLAGS) $(TSAN_DEF) -Ilib/regexp -Ilib/regexp/shim $< -o $@

build/mt-tsan/%.o: lib/%.c $(RT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c -O1 -Wno-all $(SEC_FLAGS) $(TSAN_DEF) -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@

RE_MT_TSAN_OBJ = $(patsubst lib/regexp/%.c,build/mt-tsan/regexp/%.o,$(RE_SRC))

$(SP_RT_MT_TSAN_LIB): $(RE_MT_TSAN_OBJ) $(addprefix build/mt-tsan/,$(addsuffix .o,$(RT_MEMBERS)))
	$(AR_DET) ar rcs $@ $^

tsan-archive: $(SP_RT_MT_TSAN_LIB)

# ---- The runtime under AddressSanitizer and UndefinedBehaviorSanitizer ----
# For `make rt-san-check` (tools/rt_san_check.sh), which runs the corpus
# against it as san-check compiles the corpus with the instrumented
# compiler: the runtime archives, the regexp engine and the bundled
# packages' objects built with the sanitizers into build/rt-san. A
# program's own translation unit carries most of the runtime as
# spinel_rt.h's inline code, so it is compiled with them too, at -O0: the
# instrumented -O1 compile of a test took three times as long, and the
# precompiled header saved nothing of it. COPT's defines are kept and its
# -O and -g replaced. Not built by default and not a gate leg: the pass
# compiles every program once and runs it twice.
RT_SAN_DIR = build/rt-san
# -fsanitize-recover=address: a run goes on past a report (halt_on_error=0
# in the script), so one report does not hide the ones after it
RT_SAN_FLAGS = -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fsanitize-recover=address
RT_SAN_COPT = $(filter-out -O% -g%,$(COPT)) $(RT_SAN_FLAGS)
SP_RT_SAN_LIB = $(RT_SAN_DIR)/libspinel_rt.a
SP_RT_MT_SAN_LIB = $(RT_SAN_DIR)/libspinel_rt_mt.a
RT_SAN_PKG_OBJS = $(patsubst packages/%.o,$(RT_SAN_DIR)/packages/%.o,$(BUNDLED_NATIVE_OBJS))
RT_SAN_PKG_MT_OBJS = $(patsubst packages/%.o,$(RT_SAN_DIR)/packages-mt/%.o,$(BUNDLED_NATIVE_OBJS))
# what a program's C is compiled with: the test harness's CFLAGS and
# SEC_FLAGS, with the sanitizers and -O0 -g
RT_SAN_CFLAGS = $(filter-out -O% -g%,$(CFLAGS)) $(filter-out -O%,$(RT_SAN_FLAGS)) -O0 $(SEC_FLAGS)

# Specific before generic, as in the mt pair above.
$(RT_SAN_DIR)/regexp/%.o: lib/regexp/%.c $(RE_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(RT_SAN_COPT) $(SEC_FLAGS) $(RE_CASE_FLAGS) -Ilib/regexp -Ilib/regexp/shim $< -o $@
$(RT_SAN_DIR)/mt/regexp/%.o: lib/regexp/%.c $(RE_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(RT_SAN_COPT) $(SEC_FLAGS) $(RE_CASE_FLAGS) $(MT_DEF) -Ilib/regexp -Ilib/regexp/shim $< -o $@
$(RT_SAN_DIR)/mt/%.o: lib/%.c $(RT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(RT_SAN_COPT) -Wno-all $(SEC_FLAGS) $(MT_DEF) -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@
# a package's C beside its own headers, with the system headers openssl and
# ffi are glue over (the flags of each package's rule above, together)
$(RT_SAN_DIR)/packages/%.o: packages/%.c $(RT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(RT_SAN_COPT) -Wno-all $(SEC_FLAGS) $(OPENSSL_CPPFLAGS) $(LIBFFI_CPPFLAGS) -Ilib -I$(<D) $< -o $@
$(RT_SAN_DIR)/packages-mt/%.o: packages/%.c $(RT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(RT_SAN_COPT) -Wno-all $(SEC_FLAGS) $(PKG_MT_FLAGS) $(OPENSSL_CPPFLAGS) $(LIBFFI_CPPFLAGS) -Ilib -I$(<D) $< -o $@
$(RT_SAN_DIR)/%.o: lib/%.c $(RT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(RT_SAN_COPT) -Wno-all $(SEC_FLAGS) -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@

$(SP_RT_SAN_LIB): $(patsubst lib/regexp/%.c,$(RT_SAN_DIR)/regexp/%.o,$(RE_SRC)) $(addprefix $(RT_SAN_DIR)/,$(addsuffix .o,$(RT_MEMBERS)))
	$(AR_DET) ar rcs $@ $^
$(SP_RT_MT_SAN_LIB): $(patsubst lib/regexp/%.c,$(RT_SAN_DIR)/mt/regexp/%.o,$(RE_SRC)) $(addprefix $(RT_SAN_DIR)/mt/,$(addsuffix .o,$(RT_MEMBERS)))
	$(AR_DET) ar rcs $@ $^

# The programs `make test` leaves out on this host and in this mode (the
# complement of its TESTS and PKG_TESTS, a short list) go to the script by
# name, so it runs the same selection and says what it skipped.
.PHONY: rt-san-check
rt-san-check: $(SPINEL) $(SPINEL_TIMEOUT) $(SP_RT_SAN_LIB) $(SP_RT_MT_SAN_LIB) $(RT_SAN_PKG_OBJS) $(RT_SAN_PKG_MT_OBJS)
	@RT_SAN_SPINEL="$(CURDIR)/$(SPINEL)" RT_SAN_TIMEOUT_BIN="$(CURDIR)/$(SPINEL_TIMEOUT)" \
	  RT_SAN_LIB="$(SP_RT_SAN_LIB)" RT_SAN_MT_LIB="$(SP_RT_MT_SAN_LIB)" \
	  RT_SAN_PKG_OBJS="$(RT_SAN_PKG_OBJS)" RT_SAN_PKG_MT_OBJS="$(RT_SAN_PKG_MT_OBJS)" \
	  RT_SAN_CC="$(CC)" RT_SAN_CFLAGS="$(RT_SAN_CFLAGS)" RT_SAN_MT_DEF="$(MT_DEF)" \
	  RT_SAN_LDFLAGS="$(LDFLAGS) $(GC_FLAGS)" \
	  RT_SAN_SKIP="$(filter-out $(TESTS) $(PKG_TESTS),$(wildcard test/*.rb packages/*/test/*.rb))" \
	  tools/rt_san_check.sh $(RT_SAN_FILES)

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
	$(WASI_CC) -c $(COPT) $(SEC_FLAGS) $(RE_CASE_FLAGS) $(WASI_CFLAGS) -Ilib/regexp -Ilib/regexp/shim $< -o $@

build/wasm32-wasi/wasi/%.o: lib/wasi/%.c $(WASI_SHIM_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(WASI_CFLAGS) -Ilib $< -o $@

build/wasm32-wasi/%.o: lib/%.c $(RT_HDRS) $(WASI_SHIM_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(WASI_CFLAGS) -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@

RE_WASI_OBJ = $(patsubst lib/regexp/%.c,build/wasm32-wasi/regexp/%.o,$(RE_SRC))
WASI_SHIM_OBJ = $(patsubst lib/wasi/%.c,build/wasm32-wasi/wasi/%.o,$(wildcard lib/wasi/*.c))

$(SP_RT_WASI_LIB): $(RE_WASI_OBJ) $(WASI_SHIM_OBJ) $(addprefix build/wasm32-wasi/,$(addsuffix .o,$(RT_MEMBERS)))
	@mkdir -p $(@D)
	rm -f $@ && $(WASI_AR) rcs $@ $^

BUNDLED_NATIVE_WASI_OBJS = $(patsubst %.o,%_wasi.o,$(filter-out packages/openssl/% packages/ffi/% packages/pty/%,$(BUNDLED_NATIVE_OBJS)))
packages/%_wasi.o: packages/%.c lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h $(WASI_SHIM_HDRS)
	$(WASI_CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(WASI_CFLAGS) -Ilib -I$(@D) $< -o $@

# --exceptions=abort (#8401): the same archive with no setjmp/longjmp, for a
# host without the exception-handling proposal -- no sjlj lowering, and the
# runtime's abort form of the pair (lib/sp_setjmp.h, SP_EXC_ABORT).
WASI_NOEXC_CFLAGS = $(filter-out -mllvm -wasm-enable-sjlj -wasm-use-legacy-eh=false,$(WASI_CFLAGS)) -DSP_EXC_ABORT
SP_RT_WASI_NOEXC_LIB = lib/wasm32-wasi/libspinel_rt_noexc.a

build/wasm32-wasi-noexc/regexp/%.o: lib/regexp/%.c $(RE_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) $(SEC_FLAGS) $(RE_CASE_FLAGS) $(WASI_NOEXC_CFLAGS) -Ilib/regexp -Ilib/regexp/shim $< -o $@

build/wasm32-wasi-noexc/wasi/%.o: lib/wasi/%.c $(WASI_SHIM_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(WASI_NOEXC_CFLAGS) -Ilib $< -o $@

build/wasm32-wasi-noexc/%.o: lib/%.c $(RT_HDRS) $(WASI_SHIM_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(WASI_NOEXC_CFLAGS) -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@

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
	$(WASI_CC) -c $(COPT) $(SEC_FLAGS) $(RE_CASE_FLAGS) $(WASI_NOEXC_REPORT_CFLAGS) -Ilib/regexp -Ilib/regexp/shim $< -o $@

build/wasm32-wasi-noexc-report/wasi/%.o: lib/wasi/%.c $(WASI_SHIM_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(WASI_NOEXC_REPORT_CFLAGS) -Ilib $< -o $@

build/wasm32-wasi-noexc-report/%.o: lib/%.c $(RT_HDRS) $(WASI_SHIM_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(WASI_NOEXC_REPORT_CFLAGS) -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@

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
	$(WASI_CC) -c $(COPT) $(SEC_FLAGS) $(RE_CASE_FLAGS) $(WASI_CFLAGS) $(NOGC_DEF) -Ilib/regexp -Ilib/regexp/shim $< -o $@

build/wasm32-wasi-nogc/wasi/%.o: lib/wasi/%.c $(WASI_SHIM_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(WASI_CFLAGS) $(NOGC_DEF) -Ilib $< -o $@

build/wasm32-wasi-nogc/%.o: lib/%.c $(RT_HDRS) $(WASI_SHIM_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(WASI_CFLAGS) $(NOGC_DEF) -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@

$(SP_RT_WASI_NOGC_LIB): $(patsubst lib/regexp/%.c,build/wasm32-wasi-nogc/regexp/%.o,$(RE_SRC)) \
                        $(patsubst lib/wasi/%.c,build/wasm32-wasi-nogc/wasi/%.o,$(wildcard lib/wasi/*.c)) \
                        $(addprefix build/wasm32-wasi-nogc/,$(addsuffix .o,$(RT_MEMBERS) sp_gc_none))
	@mkdir -p $(@D)
	rm -f $@ && $(WASI_AR) rcs $@ $^

build/wasm32-wasi-noexc-nogc/regexp/%.o: lib/regexp/%.c $(RE_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) $(SEC_FLAGS) $(RE_CASE_FLAGS) $(WASI_NOEXC_CFLAGS) $(NOGC_DEF) -Ilib/regexp -Ilib/regexp/shim $< -o $@

build/wasm32-wasi-noexc-nogc/wasi/%.o: lib/wasi/%.c $(WASI_SHIM_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(WASI_NOEXC_CFLAGS) $(NOGC_DEF) -Ilib $< -o $@

build/wasm32-wasi-noexc-nogc/%.o: lib/%.c $(RT_HDRS) $(WASI_SHIM_HDRS)
	@mkdir -p $(@D)
	$(WASI_CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(WASI_NOEXC_CFLAGS) $(NOGC_DEF) -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@

$(SP_RT_WASI_NOEXC_NOGC_LIB): $(patsubst lib/regexp/%.c,build/wasm32-wasi-noexc-nogc/regexp/%.o,$(RE_SRC)) \
                              $(patsubst lib/wasi/%.c,build/wasm32-wasi-noexc-nogc/wasi/%.o,$(wildcard lib/wasi/*.c)) \
                              $(addprefix build/wasm32-wasi-noexc-nogc/,$(addsuffix .o,$(RT_MEMBERS) sp_gc_none))
	@mkdir -p $(@D)
	rm -f $@ && $(WASI_AR) rcs $@ $^

BUNDLED_NATIVE_WASI_NOEXC_OBJS = $(patsubst %_wasi.o,%_wasi_noexc.o,$(BUNDLED_NATIVE_WASI_OBJS))
packages/%_wasi_noexc.o: packages/%.c lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_setjmp.h $(WASI_SHIM_HDRS)
	$(WASI_CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(WASI_NOEXC_CFLAGS) -Ilib -I$(@D) $< -o $@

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
WASM_TESTS = $(shell grep -l '^\# spinel: wasm$$' test/*.rb)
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

regexp: $(SP_RT_LIB) $(SP_RT_MT_LIB) $(SP_RT_NOGC_LIB) $(SP_RT_MT_NOGC_LIB) $(SP_RT_NOEXC_LIB) $(SP_RT_NOEXC_REPORT_LIB)

# ---- In-tree developer tools ----

# spinel-doctor / spinel-reduce / spinel-flatten: written in the spinel subset
# and compiled by spinel itself (dogfood), so their only runtime dependency is
# cc -- the same as the compiler. Each tools/<name>.rb becomes bin/spinel-<name>,
# beside the compiler, so the `spinel-<name>` command is found next to `spinel`.
# A tool that no longer fits the subset breaks the build, which keeps them honest.
TOOL_NAMES = doctor reduce flatten diff bisect cext-build
TOOL_BINS  = $(addprefix bin/spinel-,$(TOOL_NAMES))
# A tool links the bundled packages it requires (cext-build: json and tmpdir;
# spin: tmpdir), so their objects come first. Without them, `make
# bin/spinel-cext-build` in a fresh tree fails in the link, and so can a
# parallel `make`.
TOOL_LINK_OBJS = $(BUNDLED_NATIVE_OBJS) $(BUNDLED_NATIVE_MT_OBJS)

tools: $(TOOL_BINS) bin/spin

# spin: the project tool (self-hosted; see docs/spin.md). Stages the RBS
# extractor beside the compiler when vendor/rbs is fetched: a spin-driven
# build resolves --rbs via <dir-of-spinel>/spinel_rbs_extract, and without
# the copy it silently lost every .rbs seed (#1845 bounce 6).
# spin's own identity for `spin --version`: the same release and revision
# stamp the compiler carries (build/csrc/spinel_rev.h), rendered as a Ruby
# file spin requires, so the two say the same thing when they ship together.
# cmp-guarded like the header so only a HEAD move rebuilds spin.
build/spin_version.rb: build/csrc/spinel_rev.h
	@t=$@.tmp.$$$$; \
	{ echo "SPIN_RELEASE = \"$$(sed -n 's/^#define SPINEL_RELEASE "\(.*\)"/\1/p' build/csrc/spinel_rev.h)\""; \
	  echo "SPIN_BUILD_REV = \"$$(sed -n 's/^#define SPINEL_BUILD_REV "\(.*\)"/\1/p' build/csrc/spinel_rev.h)\""; } > $$t; \
	if cmp -s $$t $@; then rm -f $$t; else mv $$t $@; fi

bin/spin: tools/spin.rb tools/spin/toml.rb build/spin_version.rb $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB) $(RBS_EXTRACT_TARGET) $(TOOL_LINK_OBJS)
	$(SPINEL) -I build tools/spin.rb -o bin/spin
	@if [ -n "$(RBS_EXTRACT_TARGET)" ]; then \
	  cp -f $(RBS_EXTRACT_BIN) bin/spinel_rbs_extract; \
	  echo "$(RBS_EXTRACT_BIN) -> bin/spinel_rbs_extract"; \
	fi

bin/spinel-%: tools/%.rb tools/tool_common.rb $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB) $(TOOL_LINK_OBJS)
	@mkdir -p bin
	$(SPINEL) $< -o $@
bin/spinel-bisect: tools/bisect_search.rb

# ---- Test ----

TESTS := $(wildcard test/*.rb)
# Build-incompatible: regexp_unicode_casefold and regexp_unicode_ctype pin
# what the Unicode case and type tables answer, and either RE_NO_UNICODE_*
# switch is the ASCII build that leaves both out.
ifneq (,$(findstring RE_NO_UNICODE_,$(RE_CASE_FLAGS)))
TESTS := $(filter-out test/regexp_unicode_casefold.rb test/regexp_unicode_ctype.rb,$(TESTS))
endif
# Parser-incompatible: a program whose inline RBS annotations decide what
# it prints (`# spinel: needs-rbs-parser` in its header) runs only where
# the rbs C parser is fetched; without it the annotations are comments.
ifeq ($(wildcard $(RBS_INC)/rbs/parser.h),)
TESTS := $(filter-out $(shell grep -l '^\# spinel: needs-rbs-parser' test/*.rb),$(TESTS))
endif
# Mode-incompatible: int_overflow_raises pins raise-mode semantics; under
# --int-overflow=promote the same code auto-promotes and output diverges.
# float_to_int_out_of_range and float_to_int_boundary are the same case for
# the Float -> Integer conversions: they pin the RangeError raise mode keeps,
# which promote answers as a Bignum instead (#4688). The promote answers are
# pinned by promote_float_to_int.rb. str_to_i_overflow and
# string_to_i_overflow_raises pin
# the RangeError String#to_i and Integer() answer past sp_int in raise mode;
# promote reads a Bignum there, pinned by promote_str_to_i_bigint.rb.
# poly_call_legacy_abi_gate / poly_call_fast_abi_gate pin the raise/wrap legacy
# sp_int Method ABI classification; under promote the poly-ABI stamp gates the
# same dynamic calls instead, and the two classifications legitimately diverge
# in both directions: a target promote leaves mixed-signatured (a String or
# pointer PARAMETER beside boxed ones) declines there where legacy accepts it,
# while a pointer argument into an untyped parameter is callable there (both
# slots boxed) where legacy declines. The poly-slot promote behavior is pinned
# by promote_poly_slot_method_call instead. poly_method_return_kinds
# additionally trips a typed `.to_proc`-with-defaults promote gap (an IntArray
# default in a poly-widened callee), unrelated to the dispatch these pin.
# int_min_overflow_raises pins the RangeError an operation on -2**63 raises
# when its result leaves int64; promote answers a Bignum there, pinned by
# promote_int_min_overflow.rb.
# masgn_boxed_ivar_slot_mismatch pins the TypeError a typed Integer slot
# raises where CRuby stores the value; promote boxes the slot and answers
# CRuby's line.
# array_index_sum_overflow pins the RangeError an index sum that leaves
# int64 raises, which wrap reads at the wrapped sum; promote_array_index_sum
# is its promote counterpart.
# float_to_r_bounded and rational_string_overflow pin the closest Rational
# that fits and the RangeError a Rational past the word answers outside
# promote, where it is a big Rational (promote_rational_bignum).
# literal_array_hash_capacity counts the bytes a three-Integer Array literal
# keeps alive, as the typed Integer Array it is outside promote; promote boxes
# its elements, and a boxed Array literal still takes the sixteen-element
# buffer an empty one does.
# pow_typed_negative_base_raises pins the Math::DomainError a typed negative
# Rational or Integer base raises for a fractional power; promote boxes those
# values, and a boxed base returns CRuby's Complex.
RAISE_MODE_PINS := test/pow_typed_negative_base_raises.rb test/literal_array_hash_capacity.rb test/float_to_r_bounded.rb test/rational_string_overflow.rb test/int_overflow_raises.rb test/int_overflow_op_assign.rb test/poly_int_overflow_raises.rb test/str_to_i_overflow.rb test/string_to_i_overflow_raises.rb test/bounded_counter_unchecked_add.rb test/float_to_int_out_of_range.rb test/bigrational_to_i_out_of_range.rb test/float_to_int_boundary.rb test/poly_call_legacy_abi_gate.rb test/poly_call_fast_abi_gate.rb test/poly_method_return_kinds.rb test/int_min_overflow_raises.rb test/masgn_boxed_ivar_slot_mismatch.rb test/array_index_sum_overflow.rb test/joint_guard_key_overflow.rb
# Tests a promote gap fails, out of the promote lane until it is fixed.
# step_boxed_float_bound: under promote every Integer local is boxed, so a
# boxed limit or step is not known to be a Float or Rational, and an
# Integer's step walks the Integer loop (an_step_rat_bound).
# comparable_reopen_rational: under promote a Rational is a boxed value, and
# a boxed receiver's call to a method the program adds to Comparable takes
# Object's method or raises NoMethodError (desugar_builtin_scalar_calls
# rewrites a concrete receiver only). comparable_own_method_self_class
# calls such a method on a Rational too.
PROMOTE_GAPS := test/step_boxed_float_bound.rb test/comparable_reopen_rational.rb test/comparable_own_method_self_class.rb
ifeq ($(SPINEL_INT_OVERFLOW),promote)
TESTS := $(filter-out $(RAISE_MODE_PINS) $(PROMOTE_GAPS),$(TESTS))
# Drive the spinel front-end and the C compile in promote mode so the test
# rule actually exercises the auto-promotion path end to end.
SP_OV_FLAG := --int-overflow=promote
SP_OV_DEFINE := -DSP_INT_OVERFLOW_MODE_PROMOTE
else ifeq ($(SPINEL_INT_OVERFLOW),wrap)
# The wrap lane (`SPINEL_INT_OVERFLOW=wrap make test`): the same corpus with
# wraparound arithmetic. The raise-mode pins expect a RangeError wrap never
# raises, and promote_*.rb a Bignum wrap never makes, so both stay out (and so
# does a test whose answer needs the Bignum of the default mode's
# growth-pattern promotion, which wrap does not make: an Integer stays a
# machine integer there, #10094). stack_overflow_unhandled and stack_overflow_rescued, and
# their thread_ counterparts, guard the C stack, not arithmetic: their
# `1 + deep(n + 1)` is a checked add in raise mode, which keeps the
# recursion a call, and a plain add here, which lets clang turn it into a
# loop that never overflows the stack and runs until the test's timeout.
TESTS := $(filter-out $(RAISE_MODE_PINS) test/promote_%.rb test/stack_overflow_unhandled.rb test/stack_overflow_rescued.rb test/thread_stack_overflow_unhandled.rb test/thread_stack_overflow_rescued.rb,$(TESTS))
SP_OV_FLAG := --int-overflow=wrap
SP_OV_DEFINE := -DSP_INT_OVERFLOW_MODE_WRAP
else
# `promote_*` tests overflow on purpose and only have defined output under
# --int-overflow=promote; in raise/wrap mode they would (correctly) raise.
TESTS := $(filter-out test/promote_%.rb,$(TESTS))
ifeq ($(SPINEL_INT_OVERFLOW),wrap)
# Drive the front-end and the C compile in wrap mode (#8331), as promote is
# driven above.
SP_OV_FLAG := --int-overflow=wrap
SP_OV_DEFINE := -DSP_INT_OVERFLOW_MODE_WRAP
endif
endif
# The tests a mode answers otherwise than its .expected: those that pin
# raise mode's overflow answers, which wrap gives as wrapped values, and the
# gaps found when the mode lanes began (#8331). A gap is taken off its list
# with its fix.
ifneq ($(filter wrap promote,$(SPINEL_INT_OVERFLOW)),)
INT_OV_SKIP := $(shell grep -v '^\#' test/int-overflow/$(SPINEL_INT_OVERFLOW)-skip.txt 2>/dev/null)
TESTS := $(filter-out $(INT_OV_SKIP),$(TESTS))
endif
# A 32-bit target has a 32-bit Integer (lib/sp_types.h): a test that assumes
# the 64-bit one (values or arithmetic past 2^31, `Integer#size == 8`, a
# printed hash value, a 64-bit FFI width) says so in its first line and is
# not run there. `make CC='cc -m32'` on a 64-bit host is such a target.
ifeq ($(SPINEL_INT_BITS),32)
TESTS := $(filter-out $(shell grep -l '^\# spinel: int64' test/*.rb),$(TESTS))
endif
# Host-incompatible: io_winsize_set sets a size on a /dev/ptmx master, which
# Linux accepts; macOS takes a size on the pty's slave only, so TIOCSWINSZ on
# the master fails with ENOTTY there -- under CRuby too -- and the test cannot
# reach the slave without IO#ioctl or the pty library.
ifeq ($(shell uname -s),Darwin)
TESTS := $(filter-out test/io_winsize_set.rb,$(TESTS))
endif
# A test whose subject only Linux gives (`# spinel: linux`): a connect to a
# listener whose accept queue is full hangs there, as one to a dead host
# does, where macOS refuses it at once; and only Linux holds a process to
# chosen CPUs, for a test of what one that may use a single CPU does. Such
# a test runs on Linux alone; master's Linux jobs and the ryzen9 lanes are
# its check.
ifneq ($(shell uname -s),Linux)
TESTS := $(filter-out $(shell grep -l '^\# spinel: linux' test/*.rb),$(TESTS))
endif
# A platform that cannot give some tests their subject lists them in
# TEST_SKIP -- native Windows (win32.mk), for tests of what only a POSIX
# system answers -- and they are not run there.
ifneq ($(TEST_SKIP),)
TESTS := $(filter-out $(TEST_SKIP),$(TESTS))
endif
# TEST_SHARD=k/n runs the k-th of n slices of the corpus (1-based), the
# slice taken by position in the sorted list so every test lands in exactly
# one: CI runs the slices as parallel jobs, since the corpus is what the
# jobs' wall time is made of. The bundled packages' tests are sliced the
# same way below. Unset, the whole corpus runs.
#
# The pick is make's own: the shell is asked only for the positions (k, k+n,
# k+2n, ...), and $(word) takes those. The list itself used to go through the
# shell, `printf '%s\n' <every test> | awk ...`, as one `sh -c` string. Past
# 128 KiB, Linux refuses a single argument that long (MAX_ARG_STRLEN), so
# once the corpus names outgrew it (late September 2026, about 4,200 tests)
# make printed "/bin/sh: Argument list too long" and the pick answered
# nothing. Every CI lane then ran only the packages' tests and still passed.
# macOS has no such per-argument limit, so a local run never showed it.
ifneq ($(TEST_SHARD),)
SHARD_K := $(word 1,$(subst /, ,$(TEST_SHARD)))
SHARD_N := $(word 2,$(subst /, ,$(TEST_SHARD)))
shard_pick = $(foreach i,$(shell seq $(SHARD_K) $(SHARD_N) $(words $(1))),$(word $(i),$(1)))
SHARD_ALL := $(TESTS)
TESTS := $(call shard_pick,$(TESTS))
# TEST_ALWAYS=<file of grep -E patterns, one per line> keeps in the slice every test whose text
# matches one of them, and every test/tools_*.rb: the tests whose answer depends on the operating
# system (time, files, processes, signals, sockets, threads and fibers, the GC, FFI), which a
# rotating slice would otherwise visit once in n pushes. The macOS CI lane uses it
# (tools/os_sensitive.re). The match is the shell's: `grep -l` over the glob, not over TESTS,
# whose names as one argument were once too long for a single `sh -c` (see above).
ifneq ($(TEST_ALWAYS),)
ALWAYS_PICK := $(shell grep -lEf $(TEST_ALWAYS) test/*.rb) $(wildcard test/tools_*.rb)
TESTS := $(sort $(TESTS) $(filter $(ALWAYS_PICK),$(SHARD_ALL)))
endif
# A slice that comes out empty from a non-empty corpus means the pick
# failed. Stop, rather than let a green run test nothing.
ifneq ($(SHARD_ALL),)
ifeq ($(TESTS),)
$(error TEST_SHARD=$(TEST_SHARD) picked no test out of $(words $(SHARD_ALL)))
endif
endif
endif
TEST_RESULT_DIR ?= build/test-results
TEST_TARGETS := $(patsubst test/%.rb,$(TEST_RESULT_DIR)/%.ok,$(TESTS))

# Bundled spin packages carry their own test/*.rb (the same snapshot contract,
# runnable with `spin test` inside the package). The compiler gate runs them
# too -- bundled packages are versioned with the compiler, so a compiler change
# that breaks one must fail here, not at package-publish time. Targets are
# namespaced pkg.<package>.<test>.ok to avoid colliding with test/ names.
PKG_TESTS := $(wildcard packages/*/test/*.rb)
# Packages whose tests run on demand (`make pkg-ondemand-test`), not in
# `make test` and so not in the gate or share-strings-test: a large
# package written in Ruby whose tests would weigh on every gate run (rexml
# #9199, psych and yaml #9209, date #9255), and a library vendored unchanged
# from its upstream release (getoptlong, observer, and net-smtp inside the net
# package, whose net/http tests stay in the gate).
# The gate runs them as a leg of their own (gate-pkg-ondemand), with the
# corpus's C level; only `make test` leaves them out.
PKG_ONDEMAND := rexml psych yaml date getoptlong observer
PKG_ONDEMAND_TESTS := $(foreach p,$(PKG_ONDEMAND),$(wildcard packages/$(p)/test/*.rb)) \
                      $(wildcard packages/net/test/net_smtp_*.rb)
PKG_TESTS := $(filter-out $(PKG_ONDEMAND_TESTS),$(PKG_TESTS))
# The openssl package is glue over the SYSTEM libssl, so its tests only exist
# where the headers do -- the object drops out of BUNDLED_NATIVE_OBJS on the
# same probe, and `require "openssl"` is then an unsatisfiable require.
ifneq ($(OPENSSL_AVAILABLE),yes)
PKG_TESTS := $(filter-out packages/openssl/test/%.rb \
               $(shell grep -lE '^require .(openssl|net/https).' packages/*/test/*.rb),$(PKG_TESTS))
endif
ifneq ($(FFI_AVAILABLE),yes)
PKG_TESTS := $(filter-out packages/ffi/test/%.rb packages/fiddle/test/%.rb,$(PKG_TESTS))
endif
ifeq ($(SPINEL_INT_BITS),32)   # the same first-line marker as test/*.rb
PKG_TESTS := $(filter-out $(shell grep -l '^\# spinel: int64' packages/*/test/*.rb),$(PKG_TESTS))
endif
# sqlite3's tests need its extension, built only where libsqlite3 is
ifneq ($(SQLITE3_AVAILABLE),yes)
PKG_TESTS := $(filter-out packages/sqlite3/test/%.rb,$(PKG_TESTS))
endif
ifneq ($(TEST_SKIP),)
PKG_TESTS := $(filter-out $(TEST_SKIP),$(PKG_TESTS))
endif
ifneq ($(TEST_SHARD),)
ifeq ($(TEST_ALWAYS),)
PKG_TESTS := $(call shard_pick,$(PKG_TESTS))
endif
endif
pkg_of = $(word 2,$(subst /, ,$(1)))
PKG_TEST_TARGETS := $(foreach t,$(PKG_TESTS),$(TEST_RESULT_DIR)/pkg.$(call pkg_of,$(t)).$(notdir $(t:.rb=)).ok)
PKG_ONDEMAND_TARGETS := $(foreach t,$(PKG_ONDEMAND_TESTS),$(TEST_RESULT_DIR)/pkg.$(call pkg_of,$(t)).$(notdir $(t:.rb=)).ok)
pkg-ondemand-test: $(PKG_ONDEMAND_TARGETS)
	@bad=$$(grep -L '^PASS$$' $(PKG_ONDEMAND_TARGETS)); \
	if [ -n "$$bad" ]; then echo "pkg-ondemand-test: not passing: $$bad"; exit 1; fi; \
	echo "pkg-ondemand-test: $(words $(PKG_ONDEMAND_TARGETS)) pass ($(PKG_ONDEMAND))"
.PHONY: pkg-ondemand-test

# Warnings the generated-C -Werror check should not gate on. clang enables
# -Wunused-value by default (gcc only under -Wall, which the build disables),
# so a discarded value-producing statement-expression -- e.g. the
# `({ ...; v; })` emitted for `Fiber[:k] = v` in statement position -- fails
# CI under clang while gcc is silent. The value is intentionally discarded;
# behaviour is still gated by the output diff. Keep this list minimal.
TEST_WARN_SUPPRESS = -Wno-unused-value $(if $(filter clang,$(CC_KIND)),-fbracket-depth=4096)
# (recursively expanded: CC_KIND is defined below. clang stops at 256 nested
# brackets, which the one-face String macros of a long chain exceed; spinel's
# own driver passes the same flag to clang, src/main.c)

# The main suite compiles every generated TU with -Werror, so a pointer-type
# mismatch in emitted C fails a test. The --rbs fixtures did not: they build
# with a plain cc, which is why the one family that needs an RBS signature to
# arise -- a subclass instance in a slot the signature pins to an ancestor --
# could reach a release without any host reporting it (#3418). Only this
# diagnostic is promoted, not -Werror wholesale: these fixtures deliberately
# exercise shapes that warn for other, expected reasons.
RBS_SEED_STRICT := -Werror=incompatible-pointer-types

# ---- Precompiled runtime header for the per-test compiles ----
# Every generated test TU includes lib/spinel_rt.h. Parsing it takes a large
# share of a cache miss, so precompile it once per configuration. Three
# variants cover the plain header and the two single defines that omit
# polymorphic render or value code. GCC
# finds the .gch on the include path. Clang needs an explicit -include-pch.
# Each variant dir also carries a copy of spinel_rt.h so gcc degrades to a
# normal textual include if the .gch is unusable. Key the directory on every
# flag used to build the header. Clang can silently accept a stale PCH built
# with a different -D, including the overflow mode (#4538). Clang records
# the header's absolute path in the .gch, so the key also covers $(CURDIR).
CC_VERSION := $(shell $(CC) --version 2>/dev/null)
CC_KIND := $(if $(findstring clang,$(CC_VERSION)),clang,gcc)
PCH_FLAGS = $(CFLAGS) $(SP_OV_DEFINE) -Werror $(TEST_WARN_SUPPRESS) $(SEC_FLAGS)
# The last explicit -O wins among ordinary flags. Leave opaque options
# (such as compiler response files) to the textual include on an override.
TEST_PCH_OPT := $(if $(filter-out -O% -Wno-% -ffp-contract=off -g -g0 -g1 -g2 -g3 -D% -U% -I%,$(CFLAGS)),,$(lastword $(filter -O%,$(CFLAGS))))
# Inspect the shell's argument words. Only options with self-contained
# inputs can share a header, even if the driver accepts other spellings.
TEST_LOCAL_CFLAGS := -O | -O[0-3] | -Og | -Os | -Oz | -Ofast | \
  -g | -g[0-3] | -D?* | -U?* | -std=* | -Wall | -Wextra | -Werror | -Werror=* | -Wno-* | \
  -ffp-contract=* | -ffunction-sections | -fdata-sections | -Ilib/win32
TEST_INDIRECT_OPTS := @* | --* | -specs | -specs=* | \
  -I* | -F* | -i* | -vfsoverlay* | --sysroot* | -resource-dir* | -B* | \
  -fmodule-file* | -fmodule-map-file* | -Xclang | -Xpreprocessor | -Xlinker | -Wp,*
TEST_OPENSSL_INCLUDE := $(if $(SPINEL_OPENSSL_LIBDIR),$(patsubst %/lib,%/include,$(SPINEL_OPENSSL_LIBDIR)))
# The Makefile may export the Homebrew OpenSSL search path itself. Include
# that directory's contents in the key. User-supplied search paths fall back.
TEST_MANAGED_INCLUDE := $(filter $(TEST_OPENSSL_INCLUDE),$(CPATH))
TEST_INCLUDE_ENV := $(strip $(filter-out $(TEST_MANAGED_INCLUDE),$(CPATH)) $(C_INCLUDE_PATH) $(SDKROOT))
TEST_INDIRECT_FLAGS := $(if $(TEST_INCLUDE_ENV),1,$(shell \
  for arg in $(CC); do \
    case "$$arg" in ($(TEST_LOCAL_CFLAGS)) ;; (-* | @* | *=*) printf 1; exit;; esac; \
  done; \
  for arg in $(PCH_FLAGS); do \
    case "$$arg" in ($(TEST_LOCAL_CFLAGS)) ;; (*) printf 1; exit;; esac; \
  done))
TEST_PCH_KEY := $(if $(TEST_INDIRECT_FLAGS),,$(shell tools/result_cache.sh pch-key "$(CC)" "$(CC_VERSION)" "$(TEST_MANAGED_INCLUDE)" $(PCH_FLAGS) '$(subst ','\'',$(CURDIR))'))
PCH_ROOT := build/pch/$(CC_KIND)-$(TEST_PCH_KEY)
TEST_HOST_OS := $(shell uname -s)
TEST_PCHS := $(if $(TEST_PCH_KEY),$(addsuffix /spinel_rt.h.gch,$(addprefix $(PCH_ROOT)/,plain nopoly novalues)))
SP_LIB_HDRS := $(wildcard lib/*.h) $(PLATFORM_HDRS)

.PHONY: test-pch
test-pch: $(TEST_PCHS)

$(PCH_ROOT)/nopoly/spinel_rt.h.gch: PCH_TU_DEFINE := -DSP_TU_NO_POLY_RENDER=1
$(PCH_ROOT)/novalues/spinel_rt.h.gch: PCH_TU_DEFINE := -DSP_TU_NO_POLY_VALUES=1
ifneq ($(TEST_PCHS),)
$(TEST_PCHS): $(SP_LIB_HDRS) lib/spinel_rt_responds_generated.h
	@mkdir -p $(@D)
	@cp lib/spinel_rt.h $(@D)/spinel_rt.h
	@$(CC) $(PCH_FLAGS) $(PCH_TU_DEFINE) -Ilib -x c-header $(@D)/spinel_rt.h -o $@
endif

ifeq ($(CC_KIND),clang)
PCH_USE = -include-pch $$pchdir/spinel_rt.h.gch
# clang tests compile+link in ONE driver invocation: sccache declines to
# cache -include-pch compiles, so the split buys nothing there, and the
# extra ~2000 driver spawns are expensive on macOS (process launch cost).
# gcc keeps the split: its separate compile step is sccache-cacheable.
TEST_SINGLE_INVOKE := 1
else
PCH_USE = -I$$pchdir
TEST_SINGLE_INVOKE :=
endif

# Host CPU count (Linux nproc, macOS sysctl), a safe fallback of 4.
NPROC := $(shell nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)
# Default the standalone suite to parallel: inject -j<nproc> ONLY when the
# invocation supplied no job count of its own. Under `make -j gate` the leg
# already inherits the jobserver (a -j is in MAKEFLAGS), so this stays empty and
# there is no oversubscription; a bare `make test` / `make check` now fans the
# per-test .ok builds across the cores (~5x). An explicit `make -jN test` wins.
TEST_JOBS = $(if $(filter -j%,$(MAKEFLAGS)),,-j$(NPROC))
# `bench` is one monolithic recipe (a shell loop), so it can't fan out through
# the .ok pattern the way `test` does. Parallelize its loop with `xargs -P`
# instead -- but only when there is no jobserver to respect: under `make -j gate`
# the leg runs alongside test/optcarrot on the shared jobserver, so keep it
# serial (-P 1) there and let the jobserver schedule; a bare `make bench` uses
# all cores.
BENCH_PJOBS = $(if $(filter -j%,$(MAKEFLAGS)),1,$(NPROC))

# A regexp literal is two constants, the pattern and its flags, so whether the
# engine can read it is settled at compile time. It used to reach the engine
# only at the built program's startup, so a pattern like /[z-a]/ built clean
# and raised RegexpError when the program ran; CRuby reports it from the parse.
# There is no place for this in test/*.rb, whose harness needs the compile to
# succeed, so the refusal is checked here.
re-lit-test: $(SPINEL)
	@tmp=$$(mktemp -d /tmp/spinel-relit.XXXXXX); ok=1; \
	printf 'p(/[z-a]/i)\n' > "$$tmp/bad.rb"; \
	if $(SPINEL) "$$tmp/bad.rb" -o "$$tmp/bad" >"$$tmp/bad.out" 2>&1; then \
	  echo "re-lit-test: FAIL (a literal the engine cannot read still built)"; ok=0; \
	else \
	  grep -q 'bad.rb:1: empty range in char class: /\[z-a\]/i' "$$tmp/bad.out" || \
	    { echo "re-lit-test: FAIL (the refusal did not name the line, the pattern and its flags)"; cat "$$tmp/bad.out"; ok=0; }; \
	fi; \
	printf 'x = 1\ny = 2\np(/(?<1>a)/)\n' > "$$tmp/name.rb"; \
	if $(SPINEL) "$$tmp/name.rb" -o "$$tmp/name" >"$$tmp/name.out" 2>&1; then \
	  echo "re-lit-test: FAIL (an invalid group name still built)"; ok=0; \
	else \
	  grep -q 'name.rb:3: invalid group name <1>' "$$tmp/name.out" || \
	    { echo "re-lit-test: FAIL (the refusal named the wrong line)"; cat "$$tmp/name.out"; ok=0; }; \
	fi; \
	printf 'p("m" =~ /[a-z]/)\np("M" =~ /[a-z]/i)\n' > "$$tmp/good.rb"; \
	if $(SPINEL) "$$tmp/good.rb" -o "$$tmp/good" >"$$tmp/good.out" 2>&1; then \
	  [ "$$("$$tmp/good")" = "$$(printf '0\n0')" ] || { echo "re-lit-test: FAIL (a valid literal changed behaviour)"; "$$tmp/good"; ok=0; }; \
	else echo "re-lit-test: FAIL (a valid literal was refused)"; cat "$$tmp/good.out"; ok=0; fi; \
	printf 'x = "z-a"\nre = /[#{x}]/\np((("m" =~ re) ? 1 : 0))\n' > "$$tmp/interp.rb"; \
	if $(SPINEL) "$$tmp/interp.rb" -o "$$tmp/interp" >"$$tmp/interp.out" 2>&1; then \
	  "$$tmp/interp" >"$$tmp/interp.run" 2>&1 || true; \
	  grep -q 'empty range in char class' "$$tmp/interp.run" || \
	    { echo "re-lit-test: FAIL (an interpolated pattern should stay a runtime question)"; cat "$$tmp/interp.run"; ok=0; }; \
	else echo "re-lit-test: FAIL (an interpolated pattern was refused at compile time)"; cat "$$tmp/interp.out"; ok=0; fi; \
	rm -rf "$$tmp"; \
	if [ $$ok = 1 ]; then echo "re-lit-test: pass"; else exit 1; fi

# share-strings-test (#6765): test/share/*.rb hold answers the shared String
# gives (the copying build, gone since, refused them or answered with a
# copy). Each runs, as do the top-level test/share_strings_*.rb, plain and
# with GC stress, against its CRuby .expected. gate-props runs it. A
# compile whose inference ran to its round cap fails too: the answer can be
# right all the same, and where the rounds stopped decided what was emitted.
# The checks of the two representations' C (a handle Array, a byte or a
# handle ABI, the share plan's flows) skip the one-String mode, whose
# Strings are each one object under every name; the programs the two
# refused as a copy of a shared String answer as CRuby there, and are in
# the corpus.
SHARE_TESTS = $(wildcard test/share/*.rb test/share_strings_*.rb) \
               $(shell grep -l '^\# spinel: share$$' test/*.rb packages/*/test/*.rb)
# test/share_strings_copy_beside_alloc.rb runs at SPINEL_GC_STRESS=2 as
# well: a copy its roots lost can still read right at level 1.
ifneq ($(FFI_AVAILABLE),yes)
SHARE_SKIP = test/share/share_strings_fiddle.rb packages/ffi/test/%.rb packages/fiddle/test/%.rb
endif
# The test/rbs-seed programs that have an .expected (their CRuby answer) run
# under the flag too, with their signatures (--rbs test/rbs-seed/sig, added by
# tools/share_strings_one.sh): a seed pins a slot's type (a bare String slot
# is a byte pointer, not a handle), so the sharing decisions differ from those
# for the same program without signatures, and no program without signatures
# exercises them. A program that cannot run this way carries
# `# spinel: rbs-seed-no-share` (its reason in its header); one the flag
# answers wrongly or refuses today is listed in RBS_SEED_SHARE_SKIP, with a
# comment naming the bug it waits on. The programs are only discovered when
# vendor/rbs is fetched, as for rbs-seed-test.
RBS_SEED_SHARE_SKIP =
ifeq ($(wildcard $(RBS_INC)/rbs/parser.h),)
RBS_SEED_SHARE_TESTS =
else
RBS_SEED_SHARE_NO = $(shell grep -l '^\# spinel: rbs-seed-no-share$$' test/rbs-seed/*.rb)
RBS_SEED_SHARE_TESTS = $(foreach t,$(filter-out $(RBS_SEED_SHARE_SKIP) $(RBS_SEED_SHARE_NO),$(wildcard test/rbs-seed/*.rb)),$(if $(wildcard $(t:.rb=.expected)),$(t)))
endif
# Each program runs in tools/share_strings_one.sh, one per core: one after
# another they took about 13 minutes, the gate's longest leg by far.
share-strings-test: $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB) $(BUNDLED_NATIVE_OBJS) $(BUNDLED_NATIVE_MT_OBJS) $(if $(RBS_SEED_SHARE_TESTS),rbs-seed-extractor)
	@tmp=$$(mktemp -d "$${TMPDIR:-/tmp}/spinel-share.XXXXXX"); ok=1; \
	printf '%s\n' $(filter-out $(SHARE_SKIP),$(SHARE_TESTS)) $(RBS_SEED_SHARE_TESTS) | \
	  xargs -P $(NPROC) -n 1 sh tools/share_strings_one.sh $(SPINEL) > "$$tmp/runs" 2>&1 || ok=0; \
	cat "$$tmp/runs"; \
	if ! $(SPINEL) test/share_strings_class_value_stat_fields.rb -c --no-line-map -o "$$tmp/stat.c" >"$$tmp/out" 2>&1 || \
	   grep -q '^static .*sp_pd_[0-9a-f_]*(.*switch (_t' "$$tmp/stat.c"; then \
	  echo "share-strings-test: FAIL (Class calls of Stat field names add a dispatch)"; ok=0; \
	fi; \
	if ! $(SPINEL) test/share/share_strings_literal_queries.rb -c --no-line-map -o "$$tmp/queries.c" >"$$tmp/out" 2>&1 || \
	   grep -q 'sp_String_new_shared' "$$tmp/queries.c"; then \
	  echo "share-strings-test: FAIL (a literal query unnecessarily shares its Strings)"; ok=0; \
	fi; \
	if ! $(SPINEL) test/share/poly_ivar_store_receivers.rb -c --no-line-map -o "$$tmp/ivstore.c" >"$$tmp/out" 2>&1 || \
	   grep -q 'sp_String_new_fresh' "$$tmp/ivstore.c"; then \
	  echo "share-strings-test: FAIL (a Hash store through a boxed ivar's reader shares a String)"; ok=0; \
	fi; \
	if ! $(SPINEL) test/share/share_strings_narrow_reads.rb -c --no-line-map -o "$$tmp/reads.c" >"$$tmp/out" 2>&1 || \
	   grep -q 'sp_poly_as_strbuf' "$$tmp/reads.c"; then \
	  echo "share-strings-test: FAIL (a narrowed byte read allocates a handle)"; ok=0; \
	fi; \
	if ! $(SPINEL) test/share/share_strings_self.rb -c --no-line-map -o "$$tmp/self.c" >"$$tmp/out" 2>&1 || \
	   ! grep -q 'sp_String_receiver_return(sp_String \*self)' "$$tmp/self.c" || \
	   ! grep -q 'sp_String_receiver_bytes(sp_String \*self)' "$$tmp/self.c"; then \
	  echo "share-strings-test: FAIL (a String reopening's method does not take self as its handle)"; ok=0; \
	fi; \
	t=test/share_strings_copy_beside_alloc.rb; \
	if ! $(SPINEL) "$$t" -o "$$tmp/cba" >"$$tmp/out" 2>&1 || \
	   ! SPINEL_GC_STRESS=2 "$$tmp/cba" 2>&1 | cmp -s - "$$t.expected"; then \
	  echo "share-strings-test: FAIL (a shared String's copy beside an allocating operand is not rooted, GC stress 2)"; ok=0; \
	fi; \
	rm -rf "$$tmp"; \
	if [ $$ok = 1 ]; then echo "share-strings-test: pass"; else exit 1; fi

# `make test` always runs fresh: it wipes the prior `.ok` stamps first,
# then runs the suite. (The old incremental `test` + `retest` split is
# gone -- a stale `.ok` reading PASS was a recurring foot-gun.)
.PHONY: concat-repr-test
concat-repr-test: $(SPINEL) $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@CC="$(CC)" CFLAGS="$(CFLAGS)" SEC_FLAGS="$(SEC_FLAGS)" REF_RUBY="$(REF_RUBY)" \
	 SPINEL="$(SPINEL)" SPINEL_TIMEOUT="$(SPINEL_TIMEOUT)" sh tools/concat_repr_test.sh

# The `...` forwarding rewrite keeps its program-sized workspace off the C
# stack: a flat input of 150,000 statements compiles under a 512 KiB stack.
# One of test-run's legs.
.PHONY: forwarding-large-ast-test
forwarding-large-ast-test: $(SPINEL)
	@SPINEL="$(SPINEL)" sh tools/forwarding_large_ast_test.sh

test-run: forwarding-large-ast-test

test: lib/spinel_rt_responds_generated.h $(SPINEL_TIMEOUT) cext-header-test cext-gc-test cext-exceptions-test cext-recorder-test cext-compiler-test cext-threads-test concat-repr-test
	@if [ -z "$(TIMEOUT_BIN)" ]; then \
	  echo "WARNING: no 'timeout'/'gtimeout' on PATH -- tests run with NO time limit."; \
	  echo "         A hanging test will hang this run until the CI job's own limit."; \
	fi
	+@$(MAKE) --no-print-directory clean-test-results
	+@$(MAKE) $(TEST_JOBS) --no-print-directory test-run

# The actual run. rbs-test golden-checks the RBS extractor (cheap, C-only).
# rbs-seed-test checks the seeds actually reach the analyzer (incl. nested
# classes, #1417).
test-run: int-min-test timing-test signal-default-test source-marker-test magic-comment-test rbs-test rbs-seed-test inline-rbs-test re-lit-test value-pos-test value-edges-check implied-calls-check implied-calls-test node-kinds-check package-facts-check reject-test cli-opts-test link-names-test reach-test defer-refusals-test check-stores-test backtrace-test gc-minor-test gc-phases-test gc-stress-test gc-none-test no-bigint-test no-alloc-report-test gc-nogc-poll-test threaded-render-test gc-locality-test byref-capture-test thread-puts-test ext-test ext-cruby-test test-corpus-summary

# The test/*.rb corpus (and the bundled packages') on its own, without the
# C-side legs: what a 32-bit target runs (`make test-corpus CC='cc -m32'`),
# whose CRuby extension leg and rbs tooling have no 32-bit toolchain to
# build against.
test-corpus: lib/spinel_rt_responds_generated.h $(SPINEL_TIMEOUT)
	+@$(MAKE) --no-print-directory clean-test-results
	+@$(MAKE) $(TEST_JOBS) --no-print-directory test-corpus-summary
.PHONY: test-corpus-results
test-corpus-results: $(TEST_TARGETS) $(PKG_TEST_TARGETS)
# Batch the paths because absolute names for every stamp can exceed ARG_MAX.
# Count one matching line per file so newlines in a name cannot add to the count.
test-corpus-summary: test-corpus-results
	@if [ -z "$(TIMEOUT_BIN)" ]; then echo "Note: no 'timeout' command found; running without time limits."; fi
	@if [ -t 1 ]; then printf '\n'; fi
	@count_stamps() { printf '%s\0' "$(TEST_RESULT_DIR)"/*.ok | \
	  xargs -0 grep -hm 1 "$$1" 2>/dev/null | wc -l; }; \
	pass=$$(count_stamps '^PASS'); fail=$$(count_stamps '^FAIL'); err=$$(count_stamps '^ERR'); \
	if [ $$pass -eq 0 ] || [ $$fail -ne 0 ] || [ $$err -ne 0 ]; then \
		for f in "$(TEST_RESULT_DIR)"/*.ok; do \
		  bn=$$(basename "$$f" .ok); \
		  status=$$(cat "$$f"); \
		  if [ "$$status" = FAIL ]; then \
		    echo "FAIL: $$bn"; \
		    head -40 "$$f.diff"; \
		  elif [ "$$status" = ERR ]; then \
		    echo "ERR:  $$bn"; \
		    if [ -s "$$f.err" ]; then head -20 "$$f.err"; fi; \
		  fi; \
		done; \
	fi; \
	echo "Tests: $$pass pass, $$fail fail, $$err error"; \
	if [ $$fail -ne 0 ] || [ $$err -ne 0 ]; then exit 1; fi

# ---- Rejection diagnostics ----
# A construct spinel deliberately does not compile must name itself, at the
# Ruby line that has it. Falling through to the C compiler reports generated
# code the author never wrote (#4169).
# ext-test: the Layer-1 extension emission (docs/internals/ext-design.md):
# --ext-init/--ext-entry compile a kernel into a host-callable library, and a
# pure-C host drives it through the emitted header alone -- init, typed
# entries, and a raise caught through the exported try helper -- and a kernel
# whose entries start and join threads after an init that started some, and
# one whose at_exit hooks run when the host exits, not as its init returns,
# one that renders no Symbol and no class name (SP_TU_NO_POLY_RENDER),
# and one whose entry uses Marshal, and one whose entry calls a Struct's `new` the load redefined, a typed and
# an untyped entry that `new` one class compile, so do a typed entry and an
# --ext-class table that `new` one class, and an
# --ext-entry list longer than 2048 bytes exports every method it names.
ext-test: $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB) $(SP_RT_PIC_LIB) $(SP_RT_MT_PIC_LIB) $(BUNDLED_NATIVE_PIC_OBJS) $(SPINEL_TIMEOUT) $(PLATFORM_OBJ)
	@tmp=$$(mktemp -d /tmp/spinel-ext.XXXXXX); ok=1; \
	$(SPINEL) test/ext/kernel.rb -c --no-line-map \
	  --ext-init Init_ext_kernel \
	  --ext-entry ExtKernel.triple,ExtKernel.shout,ExtKernel.total,ExtKernel.must_pos,ExtKernel.opt_inc,ExtKernel.label,ExtKernel.find_pos \
	  -o "$$tmp/k.c" >/dev/null 2>&1 || { echo "ext-test: FAIL (emission)"; ok=0; }; \
	printf 'module M\n  def self.eat(a)\n    a.sort!\n  end\nend\nif __FILE__ == $$0\n  M.eat([2, 1])\nend\n' > "$$tmp/mut.rb"; \
	if $(SPINEL) "$$tmp/mut.rb" -c --no-line-map --ext-init spx_i --ext-entry M.eat -o "$$tmp/m.c" >"$$tmp/m.out" 2>&1; then \
	  echo "ext-test: FAIL (a parameter mutation compiled, R4)"; ok=0; \
	else grep -q "mutates its parameter" "$$tmp/m.out" || { echo "ext-test: FAIL (R4 refused without saying why)"; sed -n 1,3p "$$tmp/m.out"; ok=0; }; fi; \
	if [ $$ok -eq 1 ]; then \
	  grep -q "int main" "$$tmp/k.c" && { echo "ext-test: FAIL (main leaked into the library)"; ok=0; }; \
	  grep -q "toplevel ran" "$$tmp/k.c" || { echo "ext-test: FAIL (toplevel missing from init)"; ok=0; }; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" test/ext/host.c "$$tmp/k.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/host" 2>"$$tmp/cc.err"; then \
	    "$$tmp/host" > "$$tmp/out" 2>&1; rc=$$?; \
	    cmp -s "$$tmp/out" test/ext/expected && [ $$rc -eq 0 ] || \
	      { echo "ext-test: FAIL (host output mismatch, or status $$rc)"; diff -u test/ext/expected "$$tmp/out" || true; ok=0; }; \
	  else echo "ext-test: FAIL (host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/threads.rb -c --no-line-map --ext-init Init_ext_threads \
	      --ext-entry ExtThreads.par,ExtThreads.bg -o "$$tmp/t.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (threads emission)"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) $(MT_DEF) -Ilib -I"$$tmp" test/ext/threads_host.c "$$tmp/t.c" $(SP_RT_MT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -lpthread -o "$$tmp/thost" 2>"$$tmp/cc.err"; then \
	    $(TIMEOUT10) "$$tmp/thost" > "$$tmp/out" 2>&1; rc=$$?; \
	    printf '60\n150\n1\n' | cmp -s - "$$tmp/out" && [ $$rc -eq 0 ] || \
	      { echo "ext-test: FAIL (threads host output mismatch, or it hung, or status $$rc)"; cat "$$tmp/out"; ok=0; }; \
	  else echo "ext-test: FAIL (threads host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/at_exit.rb -c --no-line-map --ext-init Init_ext_at_exit \
	      --ext-entry ExtAtExit.go -o "$$tmp/a.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (at_exit emission)"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" test/ext/at_exit_host.c "$$tmp/a.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/ahost" 2>"$$tmp/cc.err"; then \
	    "$$tmp/ahost" > "$$tmp/out" 2>&1; rc=$$?; \
	    printf 'init returned\nentry 41\n42\nmain returns\nentry hook 41\ntoplevel hook\n' | cmp -s - "$$tmp/out" && [ $$rc -eq 3 ] || \
	      { echo "ext-test: FAIL (at_exit hooks not run at host exit, or status $$rc is not the host's 3)"; cat "$$tmp/out"; ok=0; }; \
	  else echo "ext-test: FAIL (at_exit host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/marshal.rb -c --no-line-map --ext-init Init_ext_marshal \
	      --ext-entry ExtMarshal.round_trip -o "$$tmp/s.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (marshal emission)"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" test/ext/marshal_host.c "$$tmp/s.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/shost" 2>"$$tmp/cc.err"; then \
	    "$$tmp/shost" > "$$tmp/out" 2>&1; rc=$$?; \
	    printf '[41, :sym, "str"]\n42\n' | cmp -s - "$$tmp/out" && [ $$rc -eq 0 ] || \
	      { echo "ext-test: FAIL (a library that uses Marshal answered wrong, or status $$rc)"; cat "$$tmp/out"; ok=0; }; \
	  else echo "ext-test: FAIL (the C of a library that uses Marshal did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/pic.rb -c --no-line-map --ext-init Init_ext_pic \
	      --ext-entry ExtPic.triple,ExtPic.label,ExtPic.must_pos -o "$$tmp/p.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (pic emission)"; ok=0; \
	  elif ! $(CC) -fPIC -shared -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" "$$tmp/p.c" $(SP_RT_PIC_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/libpic.so" 2>"$$tmp/cc.err"; then \
	    echo "ext-test: FAIL (the library did not link as a shared object over $(SP_RT_PIC_LIB))"; sed -n 1,6p "$$tmp/cc.err"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib test/ext/pic_host.c $(PLATFORM_OBJ) $(LDFLAGS) -ldl -o "$$tmp/phost" 2>"$$tmp/cc.err"; then \
	    "$$tmp/phost" "$$tmp/libpic.so" > "$$tmp/out" 2>&1; rc=$$?; \
	    printf '42\np0,p1,p2\np0,p1,p2,p3,p4\nraised ArgumentError: not positive: -3\nok 7\n' | cmp -s - "$$tmp/out" && [ $$rc -eq 0 ] || \
	      { echo "ext-test: FAIL (the shared object's host output mismatch, or status $$rc)"; cat "$$tmp/out"; ok=0; }; \
	  else echo "ext-test: FAIL (pic host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/threads.rb -c --no-line-map --ext-init Init_ext_threads \
	      --ext-entry ExtThreads.par,ExtThreads.bg -o "$$tmp/tp.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (threads emission for a shared object)"; ok=0; \
	  elif ! $(CC) -DSP_THREADS -fPIC -shared -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" "$$tmp/tp.c" $(SP_RT_MT_PIC_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -lpthread -o "$$tmp/libtp.so" 2>"$$tmp/cc.err"; then \
	    echo "ext-test: FAIL (the threaded library did not link as a shared object over $(SP_RT_MT_PIC_LIB))"; sed -n 1,6p "$$tmp/cc.err"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) test/ext/threads_pic_host.c $(PLATFORM_OBJ) $(LDFLAGS) -ldl -o "$$tmp/tphost" 2>"$$tmp/cc.err"; then \
	    $(TIMEOUT10) "$$tmp/tphost" "$$tmp/libtp.so" > "$$tmp/out" 2>&1; rc=$$?; \
	    printf '60\n150\n1\n' | cmp -s - "$$tmp/out" && [ $$rc -eq 0 ] || \
	      { echo "ext-test: FAIL (the threaded shared object's host output mismatch, or it hung, or status $$rc)"; cat "$$tmp/out"; ok=0; }; \
	  else echo "ext-test: FAIL (threads pic host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/pic_pkg.rb -c --no-line-map --ext-init Init_ext_pic_pkg \
	      --ext-entry ExtPicPkg.dump,ExtPicPkg.sum -o "$$tmp/q.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (pic_pkg emission)"; ok=0; \
	  else \
	    objs=$$(sed -n 's|^/\* SPINEL_LINK_OBJ: \(.*\)\.o \*/$$|\1_pic.o|p' "$$tmp/q.c"); \
	    if [ -z "$$objs" ]; then echo "ext-test: FAIL (pic_pkg's C names no package object)"; ok=0; \
	    elif ! $(CC) -fPIC -shared -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" "$$tmp/q.c" $$objs $(SP_RT_PIC_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/libq.so" 2>"$$tmp/cc.err"; then \
	      echo "ext-test: FAIL (a library requiring a package did not link as a shared object over $$objs)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; \
	    elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib test/ext/pic_pkg_host.c $(PLATFORM_OBJ) $(LDFLAGS) -ldl -o "$$tmp/qhost" 2>"$$tmp/cc.err"; then \
	      "$$tmp/qhost" "$$tmp/libq.so" > "$$tmp/out" 2>&1; rc=$$?; \
	      printf '{"n":7,"list":[1,2,3]}\n16\n' | cmp -s - "$$tmp/out" && [ $$rc -eq 0 ] || \
	        { echo "ext-test: FAIL (the package's shared object host output mismatch, or status $$rc)"; cat "$$tmp/out"; ok=0; }; \
	    else echo "ext-test: FAIL (pic_pkg host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	  fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/late_new.rb -c --no-line-map --ext-init Init_ext_late_new \
	      --ext-entry ExtLateNew.e -o "$$tmp/l.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (late_new emission)"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" test/ext/late_new_host.c "$$tmp/l.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/lhost" 2>"$$tmp/cc.err"; then \
	    "$$tmp/lhost" > "$$tmp/out" 2>&1; rc=$$?; \
	    printf '2\n3\n' | cmp -s - "$$tmp/out" && [ $$rc -eq 0 ] || \
	      { echo "ext-test: FAIL (late_new host output mismatch, or status $$rc)"; cat "$$tmp/out"; ok=0; }; \
	  else echo "ext-test: FAIL (late_new host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/no_poly.rb -c --no-line-map --ext-init Init_ext_no_poly \
	      -o "$$tmp/np.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (no_poly emission)"; ok=0; \
	  elif ! grep -q '^#define SP_TU_NO_POLY_RENDER' "$$tmp/np.c"; then \
	    echo "ext-test: FAIL (no_poly renders a value now; it no longer covers SP_TU_NO_POLY_RENDER)"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" test/ext/no_poly_host.c "$$tmp/np.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/nphost" 2>"$$tmp/cc.err"; then \
	    "$$tmp/nphost" > "$$tmp/out" 2>&1; rc=$$?; \
	    printf 'loaded 42\ninit returned\n' | cmp -s - "$$tmp/out" && [ $$rc -eq 0 ] || \
	      { echo "ext-test: FAIL (no_poly host output mismatch, or status $$rc)"; cat "$$tmp/out"; ok=0; }; \
	  else echo "ext-test: FAIL (an ext-init library with no poly rendering did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/reopen_include.rb -c --no-line-map --ext-init Init_ext_reopen_include \
	      --ext-entry ExtReopenMain.make --ext-class ExtReopenP -o "$$tmp/r.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (reopen_include emission)"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" test/ext/reopen_include_host.c "$$tmp/r.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/rhost" 2>"$$tmp/cc.err"; then \
	    "$$tmp/rhost" > "$$tmp/out" 2>&1; rc=$$?; \
	    printf 'b? -> true\nk -> 3\nnew/0 k/0 b?/0\n' | cmp -s - "$$tmp/out" && [ $$rc -eq 0 ] || \
	      { echo "ext-test: FAIL (reopen_include host output mismatch, or status $$rc)"; cat "$$tmp/out"; ok=0; }; \
	  else echo "ext-test: FAIL (reopen_include host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/rbs_object_array.rb -c --no-line-map --ext-init Init_ext_geo \
	      --ext-entry ExtGeo.pts,ExtGeo.length -o "$$tmp/g.c" >"$$tmp/g.out" 2>&1; then \
	    echo "ext-test: FAIL (rbs_object_array emission)"; ok=0; \
	  elif grep -q "not applied" "$$tmp/g.out"; then \
	    echo "ext-test: FAIL (a signature naming Array[Point] was not applied)"; grep "not applied" "$$tmp/g.out" | head -2; ok=0; \
	  elif ! grep -Fq 'sp_ExtGeo_s_length(sp_PtrArray * lv_pts)' "$$tmp/g.h" || ! grep -Fq 'sp_ExtGeo_s_pts(sp_int lv_n)' "$$tmp/g.h"; then \
	    echo "ext-test: FAIL (an entry's Array[Point] parameter is no sp_PtrArray, or its Integer no sp_int)"; grep 'sp_ExtGeo_s_' "$$tmp/g.h"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" test/ext/rbs_object_array_host.c "$$tmp/g.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/ghost" 2>"$$tmp/cc.err"; then \
	    "$$tmp/ghost" > "$$tmp/out" 2>&1; rc=$$?; \
	    printf '15.0\n' | cmp -s - "$$tmp/out" && [ $$rc -eq 0 ] || \
	      { echo "ext-test: FAIL (rbs_object_array host output mismatch, or status $$rc)"; cat "$$tmp/out"; ok=0; }; \
	  else echo "ext-test: FAIL (rbs_object_array host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/field_elems.rb -c --no-line-map --ext-init Init_ext_field_elems \
	      --ext-entry ExtFieldElems.grid,ExtFieldElems.sum_x,ExtFieldElems.box,ExtFieldElems.count_done \
	      -o "$$tmp/f.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (field_elems emission)"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" test/ext/field_elems_host.c "$$tmp/f.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/fhost" 2>"$$tmp/cc.err"; then \
	    "$$tmp/fhost" > "$$tmp/out" 2>&1; rc=$$?; \
	    printf '4\n2\n' | cmp -s - "$$tmp/out" && [ $$rc -eq 0 ] || \
	      { echo "ext-test: FAIL (field_elems host output mismatch, or status $$rc)"; cat "$$tmp/out"; ok=0; }; \
	  else echo "ext-test: FAIL (field_elems host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/methods.rb -c --no-line-map --ext-init Init_ext_methods \
	      --ext-entry ExtMethods.make,ExtMethods.loud --ext-class all -o "$$tmp/m.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (--ext-class emission)"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" test/ext/methods_host.c "$$tmp/m.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/mhost" 2>"$$tmp/cc.err"; then \
	    "$$tmp/mhost" > "$$tmp/out" 2>&1; rc=$$?; \
	    cmp -s "$$tmp/out" test/ext/expected_methods && [ $$rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class host output mismatch, or status $$rc)"; diff -u test/ext/expected_methods "$$tmp/out" || true; ok=0; }; \
	  else echo "ext-test: FAIL (--ext-class host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/methods_sub.rb -c --no-line-map --ext-init Init_ext_methods_sub \
	      --ext-entry ExtSub.make --ext-class ExtSub::Sub -o "$$tmp/m.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (--ext-class subclass emission)"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" test/ext/methods_sub_host.c "$$tmp/m.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/mshost" 2>"$$tmp/cc.err"; then \
	    "$$tmp/mshost" > "$$tmp/out" 2>&1; rc=$$?; \
	    cmp -s "$$tmp/out" test/ext/expected_methods_sub && [ $$rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class subclass host output mismatch, or status $$rc)"; diff -u test/ext/expected_methods_sub "$$tmp/out" || true; ok=0; }; \
	  else echo "ext-test: FAIL (--ext-class subclass host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/classes.rb -c --no-line-map --ext-init Init_ext_classes \
	      --ext-entry ExtClasses.new_list,ExtClasses.add,ExtClasses.pt,ExtClasses.oops -o "$$tmp/c.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (class-typed entries emission)"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" test/ext/classes_host.c "$$tmp/c.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/chost" 2>"$$tmp/cc.err"; then \
	    "$$tmp/chost" > "$$tmp/out" 2>&1; rc=$$?; \
	    printf '2\n3 6\nOops bad\n' | cmp -s - "$$tmp/out" && [ $$rc -eq 0 ] || \
	      { echo "ext-test: FAIL (class-typed entries host output mismatch, or status $$rc)"; cat "$$tmp/out"; ok=0; }; \
	  else echo "ext-test: FAIL (class-typed entries host C did not compile against the header alone)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/methods_opt.rb -c --no-line-map --ext-init Init_ext_methods_opt \
	      --ext-entry ExtOpt.make --ext-class ExtOpt::Rel -o "$$tmp/m.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (--ext-class optional parameter emission)"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" test/ext/methods_opt_host.c "$$tmp/m.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/mohost" 2>"$$tmp/cc.err"; then \
	    "$$tmp/mohost" > "$$tmp/out" 2>&1; rc=$$?; \
	    cmp -s "$$tmp/out" test/ext/expected_methods_opt && [ $$rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class optional parameter host output mismatch, or status $$rc)"; diff -u test/ext/expected_methods_opt "$$tmp/out" || true; ok=0; }; \
	  else echo "ext-test: FAIL (--ext-class optional parameter host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/methods_blk.rb -c --no-line-map --ext-init Init_ext_methods_blk \
	      --ext-entry ExtBlk.make --ext-class ExtBlk::Rel -o "$$tmp/b.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (--ext-class block emission)"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" test/ext/methods_blk_host.c "$$tmp/b.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/bhost" 2>"$$tmp/cc.err"; then \
	    "$$tmp/bhost" > "$$tmp/out" 2>&1; rc=$$?; \
	    cmp -s "$$tmp/out" test/ext/expected_methods_blk && [ $$rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class block host output mismatch, or status $$rc)"; diff -u test/ext/expected_methods_blk "$$tmp/out" || true; ok=0; }; \
	    SPINEL_GC_STRESS=1 "$$tmp/bhost" > "$$tmp/out" 2>&1; rc=$$?; \
	    cmp -s "$$tmp/out" test/ext/expected_methods_blk && [ $$rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class block host output mismatch under GC stress, or status $$rc)"; diff -u test/ext/expected_methods_blk "$$tmp/out" || true; ok=0; }; \
	  else echo "ext-test: FAIL (--ext-class block host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/methods_new.rb -c --no-line-map --ext-init Init_ext_methods_new \
	      --ext-entry ExtNew.sample,ExtNew.lazy,ExtNew.oops \
	      --ext-class ExtNew::Point,ExtNew::Opt,ExtNew::Bare,ExtNew::Kid,ExtNew::Own,ExtNew::Blk,ExtNew::Lazy,ExtNew::Deep,ExtNew::Oops,ExtNew::Kw,ExtNew::Mixed,ExtNew::Inner::Point,ExtNew::Inner::Kid,ExtNew::Home::Room,ExtNew::Priv,ExtNew::Same,ExtNew::Single,ExtNew::Custom,ExtNew::Under,ExtNew::Meta,ExtNew::Far,ExtNew::Shy,ExtNew::FromRoot \
	      -o "$$tmp/n.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (--ext-class new emission)"; ok=0; \
	  elif $(CC) -O1 -w -Ilib -I"$$tmp" test/ext/methods_new_host.c "$$tmp/n.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/nhost" 2>"$$tmp/cc.err"; then \
	    "$$tmp/nhost" > "$$tmp/out" 2>&1; rc=$$?; \
	    cmp -s "$$tmp/out" test/ext/expected_methods_new && [ $$rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class new host output mismatch, or status $$rc)"; diff -u test/ext/expected_methods_new "$$tmp/out" || true; ok=0; }; \
	    SPINEL_GC_STRESS=1 "$$tmp/nhost" > "$$tmp/out" 2>&1; rc=$$?; \
	    cmp -s "$$tmp/out" test/ext/expected_methods_new && [ $$rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class new host output mismatch under GC stress, or status $$rc)"; diff -u test/ext/expected_methods_new "$$tmp/out" || true; ok=0; }; \
	  else echo "ext-test: FAIL (--ext-class new host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/methods_kw.rb -c --no-line-map --ext-init Init_ext_methods_kw \
	      --ext-class all -o "$$tmp/k.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (--ext-class keyword emission)"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" test/ext/methods_kw_host.c "$$tmp/k.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/kwhost" 2>"$$tmp/cc.err"; then \
	    "$$tmp/kwhost" > "$$tmp/out" 2>&1; rc=$$?; \
	    cmp -s "$$tmp/out" test/ext/expected_methods_kw && [ $$rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class keyword host output mismatch, or status $$rc)"; diff -u test/ext/expected_methods_kw "$$tmp/out" || true; ok=0; }; \
	    SPINEL_GC_STRESS=1 "$$tmp/kwhost" > "$$tmp/out" 2>&1; rc=$$?; \
	    cmp -s "$$tmp/out" test/ext/expected_methods_kw && [ $$rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class keyword host output mismatch under GC stress, or status $$rc)"; diff -u test/ext/expected_methods_kw "$$tmp/out" || true; ok=0; }; \
	  else echo "ext-test: FAIL (--ext-class keyword host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/unreached_return.rb -c --no-line-map --ext-init Init_ext_unreached \
	      --ext-entry ExtUnreached.mk,ExtUnreached.add,ExtUnreached.open_ids -o "$$tmp/u.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (unreached_return emission)"; ok=0; \
	  elif ! awk '/^struct sp_Store_s \{/,/^\}/' "$$tmp/u.c" | grep -Fq 'sp_PtrArray * iv_items;'; then \
	    echo "ext-test: FAIL (an --ext-entry whose value joins an Array of one class kept it boxed)"; ok=0; \
	  fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/typed_untyped_new.rb -c --no-line-map --ext-init Init_ext_tu \
	      --ext-entry ExtTU.shape,ExtTU.mk -o "$$tmp/tu.c" >"$$tmp/tu.out" 2>&1; then \
	    echo "ext-test: FAIL (a typed and an untyped --ext-entry that new one class did not compile)"; sed -n 1,3p "$$tmp/tu.out"; ok=0; \
	  fi; \
	  for xc in ExtTC::Shape ExtTC::Maker ExtTC; do \
	    $(SPINEL) test/ext/typed_ext_class_new.rb -c --no-line-map --ext-init Init_ext_tc \
	      --ext-entry ExtTC.shape --ext-class $$xc -o "$$tmp/tc.c" >"$$tmp/tc.out" 2>&1 || \
	      { echo "ext-test: FAIL (a typed --ext-entry and --ext-class $$xc that new one class did not compile)"; sed -n 1,3p "$$tmp/tc.out"; ok=0; }; \
	  done; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/dup_leaf.rb -c --no-line-map --ext-init Init_ext_dup \
	      --ext-entry ExtDup.go --ext-class ExtDupB::Base -o "$$tmp/d.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (--ext-class path emission with two classes of one leaf name)"; ok=0; \
	  elif ! grep -Fq '"b")[1]), 0,' "$$tmp/d.c" || grep -Fq '"a")[1]), 0,' "$$tmp/d.c" || grep -Fq '"c")[1]), 0,' "$$tmp/d.c"; then \
	    echo "ext-test: FAIL (--ext-class ExtDupB::Base exports a class other than ExtDupB::Base)"; ok=0; \
	  fi; \
	  if $(SPINEL) test/ext/dup_leaf.rb -c --no-line-map --ext-init Init_ext_dup \
	      --ext-entry ExtDup.go --ext-class Base -o "$$tmp/d.c" >"$$tmp/d.out" 2>&1; then \
	    echo "ext-test: FAIL (--ext-class Base named two classes and compiled)"; ok=0; \
	  else grep -q "names 2 classes" "$$tmp/d.out" || { echo "ext-test: FAIL (--ext-class Base refused without naming both classes)"; sed -n 1,3p "$$tmp/d.out"; ok=0; }; fi; \
	  for xc in ExtDupTop ::ExtDupTop; do \
	    if ! $(SPINEL) test/ext/dup_leaf.rb -c --no-line-map --ext-init Init_ext_dup \
	        --ext-entry ExtDup.go,ExtDup.top --ext-class $$xc -o "$$tmp/d.c" >/dev/null 2>&1; then \
	      echo "ext-test: FAIL (--ext-class $$xc emission)"; ok=0; \
	    elif ! grep -Fq '"d")[1]), 0,' "$$tmp/d.c" || ! grep -Fq '"d")[1]), 1,' "$$tmp/d.c" || ! grep -Fq '"new")[1]), 1,' "$$tmp/d.c"; then \
	      echo "ext-test: FAIL (--ext-class $$xc has no row of an optional parameter or of new)"; ok=0; \
	    fi; \
	  done; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  awk 'BEGIN { print "module W"; for (i = 1; i <= 120; i++) printf "  def self.entry_with_a_long_name_%04d(x) = x + %d\n", i, i; print "end" }' > "$$tmp/w.rb"; \
	  wl=$$(awk 'BEGIN { for (i = 1; i <= 120; i++) printf "%sW.entry_with_a_long_name_%04d", (i > 1 ? "," : ""), i }'); \
	  if ! $(SPINEL) "$$tmp/w.rb" -c --no-line-map --ext-init Init_ext_wide --ext-entry "$$wl" -o "$$tmp/w.c" >"$$tmp/w.out" 2>&1; then \
	    echo "ext-test: FAIL (an --ext-entry list past 2048 bytes did not compile)"; sed -n 1,3p "$$tmp/w.out"; ok=0; \
	  elif [ $$(grep -c 'sp_W_s_entry_with_a_long_name_[0-9]*(' "$$tmp/w.h") -ne 120 ]; then \
	    echo "ext-test: FAIL (an --ext-entry list past 2048 bytes exported $$(grep -c 'sp_W_s_entry_with_a_long_name_[0-9]*(' "$$tmp/w.h") of its 120 methods)"; ok=0; \
	  fi; \
	fi; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "ext-test: pass"; else exit 1; fi

# ext-cruby-test: Layer 2 (--ext cruby): the generated shim compiles into a
# real .so and a CRuby driver runs it -- values, boundary TypeError, a kernel
# raise crossing as ArgumentError, and the toplevel constant visible through
# the fallback-shaped require. Skips cleanly without ruby dev headers.
ext-cruby-test: $(SPINEL) $(SP_RT_LIB)
	@if ! command -v ruby >/dev/null 2>&1; then echo "ext-cruby-test: skipped (no ruby)"; exit 0; fi; \
	if ! ruby -e 'exit(RUBY_VERSION.to_f >= 4.0 ? 0 : 1)' 2>/dev/null; then echo "ext-cruby-test: skipped (needs Ruby 4.0, the reference; the concurrent-calls driver has hung under 3.2)"; exit 0; fi; \
	RH=$$(ruby -e 'puts RbConfig::CONFIG["rubyhdrdir"]' 2>/dev/null); \
	RA=$$(ruby -e 'puts RbConfig::CONFIG["rubyarchhdrdir"]' 2>/dev/null); \
	DLEXT=$$(ruby -e 'puts RbConfig::CONFIG["DLEXT"]' 2>/dev/null); \
	if [ ! -f "$$RH/ruby.h" ]; then echo "ext-cruby-test: skipped (no ruby.h)"; exit 0; fi; \
	if [ "$$(uname -s)" = Darwin ]; then SOFLAGS="-bundle -Wl,-undefined,dynamic_lookup"; else SOFLAGS="-shared"; fi; \
	tmp=$$(mktemp -d /tmp/spinel-extrb.XXXXXX); ok=1; \
	$(SPINEL) test/ext/kernel.rb -c --no-line-map --ext cruby \
	  --ext-init spx_init_extk \
	  --ext-entry ExtKernel.triple,ExtKernel.shout,ExtKernel.sample,ExtKernel.total,ExtKernel.pair_sum,ExtKernel.must_pos,ExtKernel.pause_total \
	  -o "$$tmp/extk.c" >/dev/null 2>&1 || { echo "ext-cruby-test: FAIL (emission)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  if $(CC) $$SOFLAGS -fPIC -O1 -w -I"$$RH" -I"$$RA" -Ilib -Ilib/regexp -Ilib/regexp/shim -I"$$tmp" \
	       "$$tmp/extk_ext.c" "$$tmp/extk.c" $$(ls lib/*.c lib/regexp/*.c | sed 's/^/ /') \
	       $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/extk.$$DLEXT" 2>"$$tmp/cc.err"; then \
	    ( cd "$$tmp" && cp $(CURDIR)/test/ext/driver.rb . && ruby driver.rb > out 2>&1 ); rc=$$?; \
	    cmp -s "$$tmp/out" test/ext/expected_cruby && [ $$rc -eq 0 ] || \
	      { echo "ext-cruby-test: FAIL (driver output mismatch, or status $$rc)"; diff -u test/ext/expected_cruby "$$tmp/out" || true; ok=0; }; \
	  else echo "ext-cruby-test: FAIL (.so did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "ext-cruby-test: pass"; else exit 1; fi

# wrap-test: test/wrap/*.rb are compiled with --int-overflow=wrap and run
# against their .expected, which is Spinel's own: CRuby never wraps, so a
# program that lands on -2**63 by shifting or by a wrapping `+ - *` has no
# CRuby answer to snapshot. Each says so in a `# spinel: not-cruby` line. A
# `.args` file beside the program is passed on the command line, as in test/.
wrap-test: $(SPINEL) $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@tmp=$$(mktemp -d /tmp/spinel-wrap.XXXXXX); ok=1; \
	for t in test/wrap/*.rb; do \
	  args=""; if [ -f "$$t.args" ]; then args=$$(cat "$$t.args"); fi; \
	  $(SPINEL) --int-overflow=wrap "$$t" -o "$$tmp/w" >"$$tmp/w.log" 2>&1 || \
	    { echo "wrap-test: FAIL ($$t: compile)"; sed -n 1,3p "$$tmp/w.log"; ok=0; continue; }; \
	  $(TIMEOUT10) "$$tmp/w" $$args >"$$tmp/out" 2>&1; \
	  cmp -s "$$tmp/out" "$$t.expected" || \
	    { echo "wrap-test: FAIL ($$t)"; diff -u "$$t.expected" "$$tmp/out" | head -8; ok=0; }; \
	done; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "wrap-test: pass"; else exit 1; fi

# An option spinel does not know is a mistake, and building something other
# than what was asked for is the one thing it must not do quietly. Also pins
# the joined -O<n> spelling, which every C compiler takes and which used to
# fall through to the unknown-flag arm and be discarded.
# --defer-refusals: the program the compiler refuses builds anyway; a refused
# statement raises NotImplementedError when reached.
defer-refusals-test: $(SPINEL)
	@ok=1; tmp=$$(mktemp -d /tmp/spinel-defer.XXXXXX); \
	for t in $(shell grep -l '^\# spinel: defer-refusals: ' test/defer/*.rb); do \
	  rest=$$(sed -n 's/^# spinel: defer-refusals: //p' "$$t"); n=$${rest%%:*}; want="$${rest#*:} "; \
	  msg=$$(sed -n 's/^# spinel: defer-message: //p' "$$t"); msg=$${msg:-ruby2_keywords is not supported}; \
	  if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/p.c" >"$$tmp/p.out" 2>&1; then \
	    echo "defer-refusals-test: FAIL ($$t compiled without the flag)"; ok=0; fi; \
	  if ! $(SPINEL) --defer-refusals "$$t" -o "$$tmp/d" >"$$tmp/d.out" 2>&1; then \
	    echo "defer-refusals-test: FAIL ($$t: --defer-refusals still refused)"; sed -n 1,5p "$$tmp/d.out"; ok=0; continue; fi; \
	  if [ $$n -eq 1 ]; then rn="1 refusal deferred"; else rn="$$n refusals deferred"; fi; \
	  grep -q "$$rn to run time" "$$tmp/d.out" || \
	    { echo "defer-refusals-test: FAIL ($$t: deferred refusals not counted)"; sed -n 1,5p "$$tmp/d.out"; ok=0; }; \
	  "$$tmp/d" >"$$tmp/r.out" 2>"$$tmp/r.err"; st=$$?; out=$$(tr '\n' ' ' <"$$tmp/r.out"); \
	  [ "$$out" = "$$want" ] || { echo "defer-refusals-test: FAIL ($$t ran wrong: $$out)"; ok=0; }; \
	  [ $$st -ne 0 ] && grep -q "$$msg.*(NotImplementedError)" "$$tmp/r.err" || \
	    { echo "defer-refusals-test: FAIL ($$t: a refused line did not raise NotImplementedError, exit $$st)"; sed -n 1,3p "$$tmp/r.err"; ok=0; }; \
	done; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "defer-refusals-test: pass"; else exit 1; fi

.PHONY: analysis-forms-test
# One of test-run's legs, named here beside its recipe.
test-run: analysis-forms-test
# The analysis' compile-time forms (a class body's table loop), run as the
# graph load model runs them: under their test-only switch, the programs of
# test/analysis-forms/ and the table-loop tests against their .expected, and
# the table-loop refusals refused (tools/analysis_forms_check.sh).
analysis-forms-test: $(SPINEL) $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@tools/analysis_forms_check.sh $(SPINEL)

# --check-stores: each value the emitter writes as it is into a C slot of
# another C type is reported at its Ruby line, and the C is the same as without
# the flag but for the comments marking those stores. raw_stores.rb holds the
# stores master still writes raw; clean_stores.rb, stores that convert.
check-stores-test: $(SPINEL)
	@ok=1; tmp=$$(mktemp -d /tmp/spinel-stores.XXXXXX); t=test/check-stores/raw_stores.rb; \
	$(SPINEL) --check-stores "$$t" -c -o "$$tmp/k.c" >"$$tmp/k.out" 2>&1 || { echo "check-stores-test: FAIL ($$t did not compile)"; ok=0; }; \
	n=$$(grep -c 'store check' "$$tmp/k.out"); [ "$$n" -le 1 ] || { echo "check-stores-test: FAIL ($$n reports, want at most 1)"; ok=0; }; \
	$(SPINEL) "$$t" -c -o "$$tmp/p.c" >/dev/null 2>&1; \
	sed 's|/\* store check: [^*]* \*/||g' "$$tmp/k.c" | cmp -s - "$$tmp/p.c" || { echo "check-stores-test: FAIL (the flag changed the C beyond its comments)"; ok=0; }; \
	$(SPINEL) --check-stores test/check-stores/clean_stores.rb -c -o "$$tmp/c.c" >"$$tmp/c.out" 2>&1 || \
	  { echo "check-stores-test: FAIL (clean_stores.rb did not compile)"; sed -n 1,5p "$$tmp/c.out"; ok=0; }; \
	! grep -q 'store check' "$$tmp/c.out" || { echo "check-stores-test: FAIL (a store that converts was reported)"; grep 'store check' "$$tmp/c.out"; ok=0; }; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "check-stores-test: pass"; else exit 1; fi

.PHONY: symbol-map-test
# One of test-run's legs, named here beside its recipe.
test-run: symbol-map-test
# The symbol map (--emit-symbol-map, and the app.symbols.json --profile
# writes) of a program whose methods are replaced by a later def. Each
# map's C name for one of the program's methods is a function body in the
# program's C; a version no call keeps (no function) is not listed; each
# version that has a function is, by its def's line. (A map also lists
# library methods nothing calls, which have no function either; those are
# not checked here.)
symbol-map-test: $(SPINEL) $(SP_RT_LIB)
	@ok=1; tmp=$$(mktemp -d /tmp/spinel-symmap.XXXXXX); t=test/symbol-map/replaced_versions.rb; \
	$(SPINEL) "$$t" --emit-symbol-map -o "$$tmp/m.json" >"$$tmp/m.out" 2>&1 || { echo "symbol-map-test: FAIL (--emit-symbol-map)"; sed -n 1,3p "$$tmp/m.out"; ok=0; }; \
	$(SPINEL) "$$t" --profile -o "$$tmp/p" >"$$tmp/p.out" 2>&1 || { echo "symbol-map-test: FAIL (--profile)"; sed -n 1,3p "$$tmp/p.out"; ok=0; }; \
	[ "$$("$$tmp/p" 2>&1)" = "$$(printf '"A"\nnew\n[1, 2]')" ] || { echo "symbol-map-test: FAIL (the --profile build's output)"; ok=0; }; \
	$(SPINEL) "$$t" -c --no-line-map -o "$$tmp/m.c" >/dev/null 2>&1 || { echo "symbol-map-test: FAIL (-c)"; ok=0; }; \
	for map in "$$tmp/m.json" "$$tmp/p.symbols.json"; do \
	  [ -f "$$map" ] || { echo "symbol-map-test: FAIL (no map at $${map##*/})"; ok=0; continue; }; \
	  for n in $$(grep -E '"ruby":"(Dispatcher|Box|Tally)[.#]' "$$map" | grep -o '"c":"[^"]*"' | cut -d'"' -f4); do \
	    grep -qE "^[^ #].*[^A-Za-z0-9_]$$n\([^;]*\{$$" "$$tmp/m.c" || { echo "symbol-map-test: FAIL ($${map##*/} lists $$n, which the C does not define)"; ok=0; }; \
	  done; \
	  for r in 'Dispatcher.instantiate:14' 'Dispatcher.dispatch:10' 'Box#label:27' 'Box#show:23' 'Tally#count:31' 'Tally#count:38'; do \
	    n=$$(grep -c "\"ruby\":\"$${r%:*}\".*\"line\":$${r#*:}}" "$$map"); [ "$$n" = 1 ] || { echo "symbol-map-test: FAIL ($${map##*/} lists $${r%:*} of line $${r#*:} $$n times, want 1)"; ok=0; }; \
	  done; \
	  for r in 'Dispatcher.instantiate:8' 'Box#label:22'; do \
	    ! grep -q "\"ruby\":\"$${r%:*}\".*\"line\":$${r#*:}}" "$$map" || { echo "symbol-map-test: FAIL ($${map##*/} lists the replaced $${r%:*} of line $${r#*:}, which has no function)"; ok=0; }; \
	  done; \
	done; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "symbol-map-test: pass"; else exit 1; fi

.PHONY: decisions-test
# One of test-run's legs, named here beside its recipe.
test-run: decisions-test
# The decision registry (src/decide.c), on programs that between them take
# every kind of keyed decision. A compile given its own log is the compile
# unrestricted, to the byte; with every decision denied nothing is logged and
# the program still prints its .expected and exits 0, also with a collection
# at every allocation, which is when a root that was wrongly dropped shows
# (a crash after the last line printed is as wrong as a wrong line). Then the
# keys themselves: a method's, an ivar's, one read's; and that denying a kind
# with a whole-program switch of its own emits what the switch emits. Every
# kind changes some program's C when it is denied: a key that gates nothing
# would be named by no bisect. A key holds the whole of a long name.
# Each kind also has its row in the table in tools/README.md.
DECISION_TESTS = $(shell grep -l '^\# spinel: decisions$$' test/*.rb test/fixtures/decisions/*.rb)
DECISION_KINDS = aon-get case-root fetch-inert fetch-slot gc-save hc-cobound hc-joint index-sum inline-force masgn-root nn-inb nn-read no-alloc \
                 pd-hoist pow-int push-slot root-context root-elide root-frame strbuf-raw
decisions-test: $(SPINEL) $(SPINEL_TIMEOUT)
	@ok=1; tmp=$$(mktemp -d /tmp/spinel-decisions.XXXXXX); : > "$$tmp/none"; \
	if $(SPINEL) --decisions="$$tmp/absent" test/fixtures/decisions/sites.rb -c -o "$$tmp/o.c" >"$$tmp/o.out" 2>&1; then \
	  echo "decisions-test: FAIL (an allow-list that cannot be read was taken for an empty one)"; ok=0; \
	else grep -q "cannot read decisions file '$$tmp/absent'" "$$tmp/o.out" || \
	  { echo "decisions-test: FAIL (an unreadable allow-list refused without naming it)"; sed -n 1,3p "$$tmp/o.out"; ok=0; }; fi; \
	for l in "$$tmp" ""; do \
	  if $(SPINEL) --decisions="$$l" test/fixtures/decisions/sites.rb -c -o "$$tmp/o.c" >/dev/null 2>&1; then \
	    echo "decisions-test: FAIL (--decisions='$$l', a directory or no name, was taken for a list)"; ok=0; fi; \
	done; \
	printf 'puts 1\n' > "$$tmp/one.rb"; echo root-frame@stale > "$$tmp/one.log"; \
	$(SPINEL) --decisions-log="$$tmp/one.log" "$$tmp/one.rb" -c -o "$$tmp/o.c" >/dev/null 2>&1 && [ ! -s "$$tmp/one.log" ] || \
	  { echo "decisions-test: FAIL (a program that takes no decision left a log)"; ok=0; }; \
	cp "$$tmp/one.rb" "$$tmp/src.rb"; \
	if $(SPINEL) --decisions-log="$$tmp/src.rb" "$$tmp/src.rb" -c -o "$$tmp/o.c" >"$$tmp/o.out" 2>&1; then \
	  echo "decisions-test: FAIL (a log named as the source was written)"; ok=0; fi; \
	cmp -s "$$tmp/one.rb" "$$tmp/src.rb" && grep -q "refusing to overwrite '$$tmp/src.rb'" "$$tmp/o.out" || \
	  { echo "decisions-test: FAIL (a log named as the source was written over it)"; ok=0; }; \
	$(SPINEL) --force --decisions-log="$$tmp/src.rb" "$$tmp/src.rb" -c -o "$$tmp/o.c" >/dev/null 2>&1 && [ ! -s "$$tmp/src.rb" ] || \
	  { echo "decisions-test: FAIL (--force did not let a log replace a file that is not one)"; ok=0; }; \
	printf 'p@x\n' > "$$tmp/src.rb"; \
	$(SPINEL) --decisions-log="$$tmp/src.rb" "$$tmp/one.rb" -c -o "$$tmp/o.c" >/dev/null 2>&1; \
	[ "$$(cat "$$tmp/src.rb")" = 'p@x' ] || { echo "decisions-test: FAIL (a file that opens with a word and @, not a kind, was taken for a log)"; ok=0; }; \
	$(TIMEOUT10) $(SPINEL) --decisions-log=/dev/stdout test/gc_root_elided_array_slot.rb -c -o "$$tmp/o.c" 2>/dev/null | grep -qx 'root-frame@main' || \
	  { echo "decisions-test: FAIL (a log sent to a pipe did not arrive)"; ok=0; }; \
	$(SPINEL) test/fixtures/decisions/frame_and_receiver_test.rb -c -o "$$tmp/fa.c" >/dev/null 2>&1 && \
	  ! grep -q 'SP_GC_ROOT_RBVAL(_t' "$$tmp/fa.c" && grep -q 'sp_RbVal v\[' "$$tmp/fa.c" || \
	  { echo "decisions-test: FAIL (a receiver temp tested as '&& _t1' kept a registered root, not a slot of the frame)"; ok=0; }; \
	$(SPINEL) test/fixtures/decisions/frame_and_receiver_test.rb -o "$$tmp/fa" >/dev/null 2>&1 && \
	  [ "$$(SPINEL_GC_STRESS=2 $(TIMEOUT10) "$$tmp/fa" 2>&1)" = "$$(printf 'true\ntrue')" ] || \
	  { echo "decisions-test: FAIL (the program whose receiver temp is a slot of the frame does not answer true, true under SPINEL_GC_STRESS=2)"; ok=0; }; \
	$(SPINEL) test/fixtures/decisions/builtin_split_narrowed.rb -c -o "$$tmp/bs.c" >/dev/null 2>&1 && \
	  [ "$$(grep -c 'sp_poly_class_name_id(' "$$tmp/bs.c")" = 1 ] && grep 'sp_poly_class_name_id(' "$$tmp/bs.c" | grep -qE '== -120[^0-9]' && grep -q 'sp_message()' "$$tmp/bs.c" || \
	  { echo "decisions-test: FAIL (a boxed send tested builtin classes its receiver cannot be, or dropped the one it may be)"; ok=0; }; \
	n=$$(printf 'm%0700d' 0); \
	printf 'class Sprites\n  def initialize; @s = [[1, 2], [3]]; end\n  def %sa(i) = @s[i].size\n  def %sb(i) = @s[i].first\nend\ns = Sprites.new\np s.%sa(0), s.%sb(1)\n' $$n $$n $$n $$n > "$$tmp/long.rb"; \
	$(SPINEL) --decisions-log="$$tmp/long.keys" "$$tmp/long.rb" -c -o "$$tmp/o.c" >/dev/null 2>&1; \
	grep -q "#$${n}a$$" "$$tmp/long.keys" && grep -q "#$${n}b$$" "$$tmp/long.keys" || \
	  { echo "decisions-test: FAIL (two methods whose names differ after 700 characters do not each have a key)"; ok=0; }; \
	for f in $(DECISION_TESTS); do \
	  t=$$tmp/$$(basename $$f .rb); \
	  $(SPINEL) $$f -c -o "$$t.c" >/dev/null 2>&1 && cp "$$t.c" "$$t.plain" && \
	  $(SPINEL) --decisions-log="$$t.log" $$f -c -o "$$t.c" >/dev/null 2>&1 && cp "$$t.c" "$$t.logged" && \
	  $(SPINEL) --decisions="$$t.log" --decisions-log="$$t.log2" $$f -c -o "$$t.c" >/dev/null 2>&1 || \
	    { echo "decisions-test: FAIL ($$f does not compile)"; ok=0; continue; }; \
	  cmp -s "$$t.plain" "$$t.logged" || { echo "decisions-test: FAIL ($$f: writing the log changed the C)"; ok=0; }; \
	  cmp -s "$$t.plain" "$$t.c" && cmp -s "$$t.log" "$$t.log2" || \
	    { echo "decisions-test: FAIL ($$f: a compile given its own log is not the compile that wrote it)"; ok=0; }; \
	  $(SPINEL) --decisions="$$tmp/none" --decisions-log="$$t.log0" $$f -o "$$t.bin" >/dev/null 2>&1 || \
	    { echo "decisions-test: FAIL ($$f does not build with every decision denied)"; ok=0; continue; }; \
	  [ ! -s "$$t.log0" ] || { echo "decisions-test: FAIL ($$f: an empty allow-list still took $$(sed -n 1p "$$t.log0"))"; ok=0; }; \
	  for stress in 0 1; do \
	    if [ $$stress = 1 ]; then SPINEL_GC_STRESS=1 $(TIMEOUT60) "$$t.bin" > "$$t.out" 2>/dev/null; \
	    else $(TIMEOUT60) "$$t.bin" > "$$t.out" 2>/dev/null; fi; rc=$$?; \
	    [ $$rc -eq 0 ] && cmp -s "$$t.out" $$f.expected || \
	      { echo "decisions-test: FAIL ($$f is wrong with every decision denied, SPINEL_GC_STRESS=$$stress, exit $$rc)"; ok=0; }; \
	  done; \
	done; \
	cat "$$tmp"/*.log | sed 's/@.*//' | sort -u | tr '\n' ' ' > "$$tmp/kinds"; \
	[ "$$(cat "$$tmp/kinds")" = "$$(echo $(DECISION_KINDS)) " ] || \
	  { echo "decisions-test: FAIL (kinds logged: $$(cat "$$tmp/kinds"); a kind is not covered, or not listed in DECISION_KINDS)"; ok=0; }; \
	for k in $(DECISION_KINDS); do \
	  grep -q "^| \`$$k\` |" tools/README.md || { echo "decisions-test: FAIL ($$k has no row in tools/README.md)"; ok=0; }; \
	  echo "$$k" | grep -Eq '^[a-z]+(-[a-z]+)+$$' || \
	    { echo "decisions-test: FAIL ($$k is not lowercase words joined by hyphens: a log that opens with it would not be replaced)"; ok=0; }; \
	  hit=0; \
	  for f in $(DECISION_TESTS); do \
	    t=$$tmp/$$(basename $$f .rb); \
	    grep -q "^$$k@" "$$t.log" || continue; \
	    grep -v "^$$k@" "$$t.log" > "$$t.allow"; \
	    $(SPINEL) --decisions="$$t.allow" $$f -c -o "$$t.c" >/dev/null 2>&1 && ! cmp -s "$$t.plain" "$$t.c" && hit=1; \
	  done; \
	  [ $$hit = 1 ] || { echo "decisions-test: FAIL (denying every $$k changes no program's C)"; ok=0; }; \
	done; \
	t=$$tmp/gc_root_elided_array_slot; f=test/gc_root_elided_array_slot.rb; \
	for k in 'root-elide@Sprites#pixel:s' 'root-elide@Lut#load:@lut' 'gc-save@Lut#load' 'root-frame@main'; do \
	  grep -qxF "$$k" "$$t.log" || { echo "decisions-test: FAIL ($$f took no $$k)"; ok=0; }; \
	done; \
	grep -Ev '^(root-elide|root-frame|inline-force|pd-hoist)@' "$$t.log" > "$$t.allow"; \
	$(SPINEL) --decisions="$$t.allow" $$f -c -o "$$t.c" >/dev/null 2>&1 && cp "$$t.c" "$$t.denied" && \
	SPINEL_NO_PD_HOIST=1 $(SPINEL) --line-map --no-root-elision --no-root-frame --no-inline-hot $$f -c -o "$$t.c" >/dev/null 2>&1 && \
	cmp -s "$$t.denied" "$$t.c" || \
	  { echo "decisions-test: FAIL (denying the kinds that have a switch does not emit what the switches emit)"; ok=0; }; \
	printf '# only this one\n\nroot-frame@Sprites#place\n' > "$$t.allow"; \
	$(SPINEL) --decisions="$$t.allow" --decisions-log="$$t.log1" $$f -c -o "$$t.c" >/dev/null 2>&1; \
	[ "$$(cat "$$t.log1")" = 'root-frame@Sprites#place' ] && [ "$$(grep -c 'SP_GC_ROOT_FRAME(_gcf)' "$$t.c")" = 1 ] || \
	  { echo "decisions-test: FAIL (an allow-list of one method's root frame gave: $$(tr '\n' ' ' < "$$t.log1"))"; ok=0; }; \
	t=$$tmp/nil_narrowing; f=test/nil_narrowing.rb; k='nn-read@test/nil_narrowing.rb:40:8:v'; \
	grep -vxF "$$k" "$$t.log" > "$$t.allow"; \
	$(SPINEL) --decisions="$$t.allow" $$f -c -o "$$t.c" >/dev/null 2>&1; \
	[ "$$(grep -oF 'sp_oint_val(' "$$t.c" | wc -l)" -eq $$(( $$(grep -oF 'sp_oint_val(' "$$t.plain" | wc -l) + 1 )) ] || \
	  { echo "decisions-test: FAIL (denying $$k did not put back that one read's nil check)"; ok=0; }; \
	rm -rf "$$tmp"; \
	[ $$ok = 1 ] && echo "decisions-test: pass" || exit 1

cli-opts-test: $(SPINEL) $(SPINEL_TIMEOUT)
	@ok=1; tmp=$$(mktemp -d /tmp/spinel-cliopts.XXXXXX); \
	printf 'p ARGV\n' > "$$tmp/p.rb"; \
	for f in --no-such-flag --no-inline-hott -Q; do \
	  if $(SPINEL) "$$f" "$$tmp/p.rb" -c -o "$$tmp/o.c" >"$$tmp/o.out" 2>&1; then \
	    echo "cli-opts-test: FAIL ($$f was accepted)"; ok=0; \
	  else grep -qF "unknown option '$$f'" "$$tmp/o.out" || \
	    { echo "cli-opts-test: FAIL ($$f refused without naming it)"; sed -n 1,3p "$$tmp/o.out"; ok=0; }; fi; \
	done; \
	printf '#!/bin/sh\necho "$$@" >> "$$0.args"\nexec cc "$$@"\n' > "$$tmp/ccwrap"; \
	chmod +x "$$tmp/ccwrap"; \
	for o in 0 1 2; do \
	  : > "$$tmp/ccwrap.args"; \
	  $(SPINEL) -O$$o --cc="$$tmp/ccwrap" "$$tmp/p.rb" -o "$$tmp/j$$o" >"$$tmp/j.out" 2>&1 || \
	    { echo "cli-opts-test: FAIL (-O$$o joined form refused)"; sed -n 1,3p "$$tmp/j.out"; ok=0; continue; }; \
	  grep -qe "-O$$o" "$$tmp/ccwrap.args" || \
	    { echo "cli-opts-test: FAIL (-O$$o accepted but the C compiler was not given it)"; \
	      cat "$$tmp/ccwrap.args"; ok=0; }; \
	done; \
	out=$$($(SPINEL) -E "$$tmp/p.rb" --a-program-flag 2>&1); \
	[ "$$out" = '["--a-program-flag"]' ] || \
	  { echo "cli-opts-test: FAIL (run mode did not hand the program its flag: $$out)"; ok=0; }; \
	$(TIMEOUT10) $(SPINEL) "$$tmp/p.rb" -c -o /dev/stdout 2>/dev/null | grep -q 'Generated by Spinel' || \
	  { echo "cli-opts-test: FAIL (C sent to a pipe through -o /dev/stdout did not arrive)"; ok=0; }; \
	$(SPINEL) -g test/debug/ivar_nil_before_setup.rb -o "$$tmp/dbg" >"$$tmp/dbg.out" 2>&1 && \
	  "$$tmp/dbg" 2>&1 | cmp -s - test/debug/ivar_nil_before_setup.rb.expected || \
	  { echo "cli-opts-test: FAIL (a -g build did not raise NoMethodError for an unset ivar, #5960)"; ok=0; }; \
	$(SPINEL) -g test/debug/ivar_hash_merge_poly_key.rb -o "$$tmp/dbgm" >"$$tmp/dbgm.out" 2>&1 && \
	  "$$tmp/dbgm" 2>&1 | cmp -s - test/debug/ivar_hash_merge_poly_key.rb.expected || \
	  { echo "cli-opts-test: FAIL (a -g build's ivar nil test went ahead of the merge receiver's hold)"; sed -n 1,3p "$$tmp/dbgm.out"; ok=0; }; \
	$(SPINEL) -I test/require_load_path test/require_load_path/main.rb -o "$$tmp/lp" >"$$tmp/lp.out" 2>&1 && \
	  "$$tmp/lp" 2>&1 | cmp -s - test/require_load_path/main.rb.expected || \
	  { echo "cli-opts-test: FAIL (a file reached by -I require and by require_relative loaded twice, or a require naming the .rb found nothing)"; ok=0; }; \
	mkdir -p "$$tmp/shadow/openssl"; printf 'module OpenSSL\n  def self.whoami = "project"\nend\n' > "$$tmp/shadow/openssl/openssl.rb"; \
	printf 'require "openssl"\nputs OpenSSL.whoami\n' > "$$tmp/shadow.rb"; \
	$(SPINEL) -I "$$tmp/shadow" "$$tmp/shadow.rb" -o "$$tmp/shadowbin" >"$$tmp/shadow.out" 2>&1 && [ "$$("$$tmp/shadowbin")" = "project" ] || \
	  { echo "cli-opts-test: FAIL (a project's package did not shadow the bundled one of the same name, #7207)"; sed -n 1,3p "$$tmp/shadow.out"; ok=0; }; \
	links=""; i=0; while [ $$i -lt 70 ]; do links="$$links --link -lm"; i=$$((i + 1)); done; \
	$(SPINEL) "$$tmp/p.rb" $$links --link -lsp_last_link --print-build 2>/dev/null | grep -q 'lib -lsp_last_link' || \
	  { echo "cli-opts-test: FAIL (a --link past the 64th was dropped)"; ok=0; }; \
	mkdir "$$tmp/feats"; : > "$$tmp/feats.rb"; i=0; while [ $$i -lt 130 ]; do \
	  echo "F$$i = $$i" > "$$tmp/feats/f$$i.rb"; echo "require \"f$$i\"" >> "$$tmp/feats.rb"; i=$$((i + 1)); done; \
	printf 'require "ostruct"\nputs OpenStruct.new(a: 1).a\n' >> "$$tmp/feats.rb"; \
	$(SPINEL) -I "$$tmp/feats" --strict-require "$$tmp/feats.rb" -c -o "$$tmp/feats.c" >"$$tmp/feats.out" 2>&1 || \
	  { echo "cli-opts-test: FAIL (a require past the 128th feature was not recorded)"; sed -n 1,3p "$$tmp/feats.out"; ok=0; }; \
	printf 'require "optparse"\np require "rbconfig"\np require "rubygems"\nputs RbConfig::CONFIG["host_os"].empty?\n' > "$$tmp/rbc.rb"; \
	$(SPINEL) --strict-require "$$tmp/rbc.rb" -o "$$tmp/rbc" >"$$tmp/rbc.out" 2>&1 && [ "$$("$$tmp/rbc" | tr '\n' ' ')" = "false false false " ] || \
	  { echo "cli-opts-test: FAIL (--strict-require refused rbconfig or rubygems, which the parser splices; optparse requires rbconfig, #9441)"; sed -n 1,3p "$$tmp/rbc.out"; ok=0; }; \
	incs=""; i=0; while [ $$i -lt 70 ]; do mkdir -p "$$tmp/roots/r$$i"; incs="$$incs -I $$tmp/roots/r$$i"; i=$$((i + 1)); done; \
	echo 'puts "deep root"' > "$$tmp/roots/r69/deep_root.rb"; echo 'require "deep_root"' > "$$tmp/dr.rb"; \
	$(SPINEL) $$incs "$$tmp/dr.rb" -o "$$tmp/dr" >"$$tmp/dr.out" 2>&1 && [ "$$("$$tmp/dr")" = "deep root" ] || \
	  { echo "cli-opts-test: FAIL (an -I root past the 64th was dropped)"; sed -n 1,3p "$$tmp/dr.out"; ok=0; }; \
	printf 'puts "hello"\n' > "$$tmp/hello.rb"; printf 'puts "ab".crypt("ab")\n' > "$$tmp/crypt.rb"; \
	if $(SPINEL) "$$tmp/hello.rb" --print-build 2>&1 | grep -q -- "-lcrypt"; then \
	  echo "cli-opts-test: FAIL (a program without String#crypt links libcrypt)"; ok=0; fi; \
	if [ "$$(uname)" = Linux ] && ! $(SPINEL) "$$tmp/crypt.rb" --print-build 2>&1 | grep -q -- "-lcrypt"; then \
	  echo "cli-opts-test: FAIL (String#crypt does not link libcrypt)"; ok=0; fi; \
	rm -rf "$$tmp"; \
	[ $$ok = 1 ] && echo "cli-opts-test: pass" || exit 1

# A program that also links mruby (libmruby.a) gets mruby's own mrb_malloc,
# mrb_str_new, ... The regexp engine must not define those names. If it does,
# the link fails (GNU ld), or the engine calls mruby's copy and crashes (ld64).
# test/link-names/foreign_mrb.c defines the names and aborts if one is called.
# A class nothing names keeps none of its methods (#10592): each program in
# test/reach lists the functions its C must not mention (`# absent:`) and
# the ones it must (`# present:`), and runs to its .expected.
reach-test: $(SPINEL) $(SP_RT_LIB)
	@ok=1; tmp=$$(mktemp -d /tmp/spinel-reach.XXXXXX); \
	for t in test/reach/*.rb; do \
	  if ! $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/p.c" >"$$tmp/b.out" 2>&1; then \
	    echo "reach-test: FAIL ($$t: no C)"; sed -n 1,5p "$$tmp/b.out"; ok=0; continue; fi; \
	  for f in $$(sed -n 's/^# absent: //p' "$$t"); do \
	    ! grep -qw "$$f" "$$tmp/p.c" || { echo "reach-test: FAIL ($$t: the C has $$f)"; ok=0; }; done; \
	  for f in $$(sed -n 's/^# present: //p' "$$t"); do \
	    grep -qw "$$f" "$$tmp/p.c" || { echo "reach-test: FAIL ($$t: the C lacks $$f)"; ok=0; }; done; \
	  if $(SPINEL) "$$t" -o "$$tmp/p" >"$$tmp/b.out" 2>&1 && "$$tmp/p" >"$$tmp/r.out" 2>&1 && cmp -s "$$tmp/r.out" "$$t.expected"; then :; \
	  else echo "reach-test: FAIL ($$t did not build or printed other output)"; sed -n 1,5p "$$tmp/b.out" "$$tmp/r.out"; ok=0; fi; \
	done; \
	rm -rf "$$tmp"; \
	[ $$ok = 1 ] && echo "reach-test: pass" || exit 1

link-names-test: $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB)
	@ok=1; tmp=$$(mktemp -d /tmp/spinel-linknames.XXXXXX); t=test/link-names/regexp_program.rb; \
	for a in $(SP_RT_LIB) $(SP_RT_MT_LIB); do \
	  s=$$(nm -gP --defined-only "$$a") || { echo "link-names-test: FAIL (nm could not read $$a)"; ok=0; continue; }; \
	  n=$$(echo "$$s" | awk '$$1 ~ /^_?mrb_/ { print $$1 }' | sort -u); \
	  [ -z "$$n" ] || { echo "link-names-test: FAIL ($$a defines mruby names: $$(echo $$n | tr '\n' ' '))"; ok=0; }; \
	done; \
	$(CC) -c test/link-names/foreign_mrb.c -o "$$tmp/foreign_mrb.o" || ok=0; \
	if $(SPINEL) "$$t" --link "$$tmp/foreign_mrb.o" -o "$$tmp/p" >"$$tmp/b.out" 2>&1; then \
	  ! grep -qE 'duplicate symbol|multiple definition' "$$tmp/b.out" || \
	    { echo "link-names-test: FAIL (the link saw two definitions of a name)"; grep -E 'duplicate symbol|multiple definition' "$$tmp/b.out" | sort -u | sed -n 1,5p; ok=0; }; \
	  "$$tmp/p" >"$$tmp/r.out" 2>&1; rc=$$?; \
	  [ $$rc -eq 0 ] && cmp -s "$$tmp/r.out" "$$t.expected" || \
	    { echo "link-names-test: FAIL (the program exited $$rc or printed other output)"; sed -n 1,5p "$$tmp/r.out"; ok=0; }; \
	else echo "link-names-test: FAIL (the program did not build next to mruby's names)"; sed -n 1,5p "$$tmp/b.out"; ok=0; fi; \
	rm -rf "$$tmp"; \
	[ $$ok = 1 ] && echo "link-names-test: pass" || exit 1

.PHONY: string-minus-reject-test
string-minus-reject-test: $(SPINEL)
	@ok=1; tmp=$$(mktemp -d /tmp/spinel-string-minus.XXXXXX); \
	for t in $(shell grep -l '^\# spinel: reject-string-minus$$' test/reject/*.rb); do \
	  rm -f "$$tmp/out.c"; \
	  if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/out.c" >"$$tmp/out.log" 2>&1; then \
	    echo "string-minus-reject-test: FAIL ($$t compiled)"; ok=0; \
	  elif ! grep -qF "undefined method '-' for an instance of String (NoMethodError)" "$$tmp/out.log" || \
	       [ -e "$$tmp/out.c" ]; then \
	    echo "string-minus-reject-test: FAIL ($$t refusal diagnostic/output)"; ok=0; \
	  fi; \
	done; rm -rf "$$tmp"; \
	[ $$ok = 1 ] && echo "string-minus-reject-test: pass" || exit 1

reject-test: string-minus-reject-test $(SPINEL)
	@ok=1; tmp=$$(mktemp -d /tmp/spinel-reject.XXXXXX); \
	t=test/reject/string_split_local_each_rescue_modifier_retry.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/r.c" >"$$tmp/r.out" 2>&1; then \
	  echo "reject-test: FAIL (string_split_local_each_rescue_modifier_retry compiled)"; ok=0; \
	else grep -q "unsupported retry (outside rescue)" "$$tmp/r.out" || \
	  { echo "reject-test: FAIL (string_split_local_each_rescue_modifier_retry rejected without saying why)"; head -5 "$$tmp/r.out"; ok=0; }; fi; \
	t=test/reject/scrub_bang_block.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/r.c" >"$$tmp/r.out" 2>&1; then \
	  echo "reject-test: FAIL (scrub_bang_block compiled)"; ok=0; \
	else grep -q "scrub! with a block" "$$tmp/r.out" || \
	  { echo "reject-test: FAIL (scrub_bang_block rejected without saying why)"; head -5 "$$tmp/r.out"; ok=0; }; fi; \
	t=test/reject/ffi_source_undeclared_call.rb; \
	if $(SPINEL) "$$t" -o "$$tmp/fsu" >"$$tmp/r.out" 2>&1; then \
	  echo "reject-test: FAIL (an ffi_source call to an undeclared function built)"; ok=0; \
	else grep -Eq "(undeclared function|implicit declaration of function) .lfind" "$$tmp/r.out" || \
	  { echo "reject-test: FAIL (an ffi_source call to an undeclared function refused without saying why)"; head -5 "$$tmp/r.out"; ok=0; }; fi; \
	t=test/reject/ffi_lib_runtime_name.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/r.c" >"$$tmp/r.out" 2>&1; then \
	  echo "reject-test: FAIL (an ffi_lib name that does not fold compiled)"; ok=0; \
	else grep -q "ffi_lib. expects a compile-time string" "$$tmp/r.out" || \
	  { echo "reject-test: FAIL (an ffi_lib name that does not fold refused without saying why)"; head -5 "$$tmp/r.out"; ok=0; }; fi; \
	t=test/reject/ffi_lib_runtime_candidate.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/r.c" >"$$tmp/r.out" 2>&1; then \
	  echo "reject-test: FAIL (an ffi_lib Array candidate that does not fold compiled)"; ok=0; \
	else grep -q "ffi_lib. expects a compile-time string" "$$tmp/r.out" || \
	  { echo "reject-test: FAIL (an ffi_lib Array candidate that does not fold refused without saying why)"; head -5 "$$tmp/r.out"; ok=0; }; fi; \
	$(SPINEL) test/ffi-lib/cwd_relative.rb -c --no-line-map -o "$$tmp/fcr.c" >/dev/null 2>&1 || { echo "reject-test: FAIL (ffi-lib/cwd_relative: -c)"; ok=0; }; \
	grep -Fq "/* SPINEL_LINK: $$(pwd)/libspinel_cwd_probe.so */" "$$tmp/fcr.c" || \
	  { echo "reject-test: FAIL (a one-argument File.expand_path in ffi_lib did not name the working directory)"; grep 'SPINEL_LINK' "$$tmp/fcr.c"; ok=0; }; \
	t=test/reject/singleton_on_untraceable_recv.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/r.c" >"$$tmp/r.out" 2>&1; then \
	  echo "reject-test: FAIL (a singleton def on an untraceable receiver compiled)"; ok=0; \
	else grep -q "singleton method that needs a self, on a receiver that is not one user-class instance" "$$tmp/r.out" || \
	  { echo "reject-test: FAIL (rejected without saying why)"; sed -n 1,5p "$$tmp/r.out"; ok=0; }; fi; \
	t=test/reject/singleton_untraced_no_self.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/r.c" >"$$tmp/r.out" 2>&1; then \
	  echo "reject-test: FAIL (a singleton def no call could reach compiled)"; ok=0; \
	else n=$$(grep -c "singleton method on a receiver spinel cannot trace to one" "$$tmp/r.out"); [ "$$n" -eq 16 ] || \
	  { echo "reject-test: FAIL (refused $$n of 16 untraced singleton defs)"; sed -n 1,9p "$$tmp/r.out"; ok=0; }; fi; \
	t=test/reject/new_receiver_class_method_still_reached.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/nrc.c" >"$$tmp/nrc.out" 2>&1; then \
	  echo "reject-test: FAIL (a called class method's provable NoMethodError compiled)"; ok=0; \
	else grep -q "undefined method '\[\]=' for a Class" "$$tmp/nrc.out" || \
	  { echo "reject-test: FAIL (a called class method's NoMethodError rejected without saying why)"; sed -n 1,5p "$$tmp/nrc.out"; ok=0; }; fi; \
	t=test/reject/self_call_in_block_still_reaches_class_method.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/scb.c" >"$$tmp/scb.out" 2>&1; then \
	  echo "reject-test: FAIL (a class method a block's self call reaches compiled its provable NoMethodError)"; ok=0; \
	else grep -q "undefined method '\[\]=' for a Class" "$$tmp/scb.out" || \
	  { echo "reject-test: FAIL (a block's self call into a class method rejected without saying why)"; sed -n 1,5p "$$tmp/scb.out"; ok=0; }; fi; \
	t=test/reject/new_receiver_class_chain_still_reached.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/ncc.c" >"$$tmp/ncc.out" 2>&1; then \
	  echo "reject-test: FAIL (a called class-side super chain's provable NoMethodError compiled)"; ok=0; \
	else grep -q "undefined method '\[\]=' for a Class" "$$tmp/ncc.out" || \
	  { echo "reject-test: FAIL (a called class-side super chain's NoMethodError rejected without saying why)"; sed -n 1,5p "$$tmp/ncc.out"; ok=0; }; fi; \
	t=test/reject/redo_unlabeled_iterator.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/rui.c" >"$$tmp/rui.out" 2>&1; then \
	  echo "reject-test: FAIL (a redo with no label for it compiled)"; ok=0; \
	else grep -q "redo in this block" "$$tmp/rui.out" || \
	  { echo "reject-test: FAIL (a redo with no label rejected without saying why)"; sed -n 1,5p "$$tmp/rui.out"; ok=0; }; fi; \
	t=test/reject/instance_exec_untraced_proc_param.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/iup.c" >"$$tmp/iup.out" 2>&1; then \
	  echo "reject-test: FAIL (instance_exec of an untraceable proc parameter compiled)"; ok=0; \
	else grep -q "proc parameter some call site hands a value" "$$tmp/iup.out" || \
	  { echo "reject-test: FAIL (an untraceable proc parameter rejected without saying why)"; sed -n 1,5p "$$tmp/iup.out"; ok=0; }; fi; \
	t=test/reject/class_body_block_next.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/cbn.c" >"$$tmp/cbn.out" 2>&1; then \
	  echo "reject-test: FAIL (a next in a class body block compiled)"; ok=0; \
	else grep -q "next in a block that is a class body" "$$tmp/cbn.out" || \
	  { echo "reject-test: FAIL (a next in a class body block rejected without saying why)"; sed -n 1,5p "$$tmp/cbn.out"; ok=0; }; fi; \
	for t in $(shell grep -l '^\# spinel: reject-subclass-yield$$' test/reject/*.rb); do \
	  if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/yms.c" >"$$tmp/yms.out" 2>&1; then \
	    echo "reject-test: FAIL ($$t compiled)"; ok=0; \
	  else grep -q "defined only in subclasses" "$$tmp/yms.out" || \
	    { echo "reject-test: FAIL ($$t refused without saying why)"; sed -n 1,5p "$$tmp/yms.out"; ok=0; }; fi; \
	done; \
	t=test/reject/instance_exec_default_ivar_write.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/idw.c" >"$$tmp/idw.out" 2>&1; then \
	  echo "reject-test: FAIL (an ivar written in a block default on a value with no ivars compiled)"; ok=0; \
	else grep -q "on a value with no instance variable layout" "$$tmp/idw.out" || \
	  { echo "reject-test: FAIL (an ivar written in a block default rejected without saying why)"; sed -n 1,5p "$$tmp/idw.out"; ok=0; }; fi; \
	for t in $(shell grep -l '^\# spinel: reject-string-method$$' test/reject/*.rb); do \
	  if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/smm.c" >"$$tmp/smm.out" 2>&1; then \
	    echo "reject-test: FAIL ($$t, a Method bound to a String mutator, compiled)"; ok=0; \
	  else grep -q "String#method is not supported for a method that changes the String in place" "$$tmp/smm.out" || \
	    { echo "reject-test: FAIL ($$t, a Method bound to a String mutator, rejected without saying why)"; sed -n 1,5p "$$tmp/smm.out"; ok=0; }; fi; \
	done; \
	for t in $(shell grep -l '^\# spinel: reject-lazy-mutation$$' test/reject/*.rb); do \
	  if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/lsm.c" >"$$tmp/lsm.out" 2>&1; then \
	    echo "reject-test: FAIL ($$t, a lazy stage changing its String element, compiled)"; ok=0; \
	  else grep -q "a lazy stage's block that changes its String element in place" "$$tmp/lsm.out" || \
	    { echo "reject-test: FAIL ($$t, a lazy stage changing its String element, rejected without saying why)"; sed -n 1,5p "$$tmp/lsm.out"; ok=0; }; fi; \
	done; \
	t=test/reject/string_mutator_jump_arm.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/mja.c" >"$$tmp/mja.out" 2>&1; then \
	  echo "reject-test: FAIL (a String mutator on a conditional with a returning arm compiled)"; ok=0; \
	else grep -q "unsupported expression" "$$tmp/mja.out" || \
	  { echo "reject-test: FAIL (a returning arm under a String mutator rejected without saying why)"; sed -n 1,5p "$$tmp/mja.out"; ok=0; }; fi; \
	for t in $(shell grep -l '^\# spinel: reject-last-keyword$$' test/reject/*.rb); do \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/kwlast.c" >"$$tmp/kwlast.out" 2>&1; then \
	  echo "reject-test: FAIL (a final splat carrying a String variable compiled: $$t)"; ok=0; \
	else grep -q 'splatted Hash literal' "$$tmp/kwlast.out" || \
	  { echo "reject-test: FAIL (a final splat rejected without saying why: $$t)"; sed -n 1,5p "$$tmp/kwlast.out"; ok=0; }; fi; \
	done; \
	t=test/reject/toplevel_include_yield_ivar_target.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/tiv.c" >"$$tmp/tiv.out" 2>&1; then \
	  echo "reject-test: FAIL (an included method assigning an ivar as a multiple-assignment target compiled)"; ok=0; \
	else grep -q "as a multiple-assignment target" "$$tmp/tiv.out" || \
	  { echo "reject-test: FAIL (included ivar target rejected without saying why)"; sed -n 1,5p "$$tmp/tiv.out"; ok=0; }; fi; \
	for t in $(shell grep -l '^\# spinel: reject-super-value$$' test/reject/*.rb); do \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/siv.c" >"$$tmp/siv.out" 2>&1; then \
	  echo "reject-test: FAIL (the value of super in initialize compiled: $$t)"; ok=0; \
	else grep -q "unsupported value of \`super\` in initialize" "$$tmp/siv.out" || \
	  { echo "reject-test: FAIL (the value of super in initialize rejected without saying why: $$t)"; sed -n 1,5p "$$tmp/siv.out"; ok=0; }; fi; \
	done; \
	for t in $(shell grep -l '^\# spinel: reject-unsupported: ' test/reject/*.rb); do \
	  why=$$(sed -n 's/^# spinel: reject-unsupported: //p' "$$t"); \
	  if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/un.c" >"$$tmp/un.out" 2>&1; then \
	    echo "reject-test: FAIL ($$t compiled: a construct the compiler refuses)"; ok=0; \
	  else grep -qF "$$why" "$$tmp/un.out" || \
	    { echo "reject-test: FAIL ($$t refused without saying why)"; sed -n 1,5p "$$tmp/un.out"; ok=0; }; fi; \
	done; \
	for t in $(shell grep -l '^\# spinel: reject-send-super$$' test/reject/*.rb); do \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/ss.c" >"$$tmp/ss.out" 2>&1; then \
	  echo "reject-test: FAIL (super from a program-defined send into Object#send compiled: $$t)"; ok=0; \
	else grep -q "unsupported \`super\` in a program-defined \`send\`" "$$tmp/ss.out" || \
	  { echo "reject-test: FAIL (super from a program-defined send rejected without saying why: $$t)"; sed -n 1,5p "$$tmp/ss.out"; ok=0; }; fi; \
	done; \
	t=test/reject/forwarding_super_yielding_optional.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/fy.c" >"$$tmp/fy.out" 2>&1; then \
	  echo "reject-test: FAIL (super(...) into a yielding parent with an optional compiled)"; ok=0; \
	else grep -q "the forwarded arguments cannot leave one out" "$$tmp/fy.out" || \
	  { echo "reject-test: FAIL (super(...) into a yielding parent rejected without saying why)"; sed -n 1,5p "$$tmp/fy.out"; ok=0; }; fi; \
	t=test/reject/forwarding_builtin_uneven_calls.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/fb.c" >"$$tmp/fb.out" 2>&1; then \
	  echo "reject-test: FAIL (... into a builtin from calls of different arities compiled)"; ok=0; \
	else grep -q "forwarded into a builtin method, from calls that do not all pass the same number" "$$tmp/fb.out" || \
	  { echo "reject-test: FAIL (... into a builtin rejected without saying why)"; sed -n 1,5p "$$tmp/fb.out"; ok=0; }; fi; \
	t=test/reject/class_then_module.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/m.c" >"$$tmp/m.out" 2>&1; then \
	  echo "reject-test: FAIL (#4309: a constant declared class and then module compiled)"; ok=0; \
	else grep -q "Thing is not a module" "$$tmp/m.out" || \
	  { echo "reject-test: FAIL (#4309: rejected without saying why)"; sed -n 1,5p "$$tmp/m.out"; ok=0; }; fi; \
	for t in $(shell grep -l '^\# spinel: reject-builtin-module: ' test/reject/*.rb); do \
	  why=$$(sed -n 's/^# spinel: reject-builtin-module: //p' "$$t"); \
	  if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/bm.c" >"$$tmp/bm.out" 2>&1; then \
	    echo "reject-test: FAIL ($$t compiled: a builtin module reopened as a class)"; ok=0; \
	  else grep -qF "$$why" "$$tmp/bm.out" || \
	    { echo "reject-test: FAIL ($$t refused without saying why)"; sed -n 1,5p "$$tmp/bm.out"; ok=0; }; fi; \
	done; \
	for t in $(shell grep -l '^\# spinel: reject-builtin-class: ' test/reject/*.rb); do \
	  why=$$(sed -n 's/^# spinel: reject-builtin-class: //p' "$$t"); \
	  if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/nc.c" >"$$tmp/nc.out" 2>&1; then \
	    echo "reject-test: FAIL ($$t compiled: a builtin class built in C was reopened)"; ok=0; \
	  else grep -qF "$$why" "$$tmp/nc.out" || \
	    { echo "reject-test: FAIL ($$t refused without saying why)"; sed -n 1,5p "$$tmp/nc.out"; ok=0; }; fi; \
	done; \
	for t in $(shell grep -l '^\# spinel: reject-compact-path: ' test/reject/*.rb); do \
	  why=$$(sed -n 's/^# spinel: reject-compact-path: //p' "$$t"); \
	  if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/cp.c" >"$$tmp/cp.out" 2>&1; then \
	    echo "reject-test: FAIL ($$t compiled: a compact path was placed under the wrong parent)"; ok=0; \
	  else grep -qF "$$why" "$$tmp/cp.out" || \
	    { echo "reject-test: FAIL ($$t refused without saying why)"; sed -n 1,5p "$$tmp/cp.out"; ok=0; }; fi; \
	done; \
	t=test/reject/compact_class_internal_name_clash.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/q.c" >"$$tmp/q.out" 2>&1; then \
	  echo "reject-test: FAIL ($$t compiled: two classes share an internal name)"; ok=0; \
	else grep -q "takes the internal name X__Foo" "$$tmp/q.out" || \
	  { echo "reject-test: FAIL ($$t rejected without saying why)"; sed -n 1,5p "$$tmp/q.out"; ok=0; }; fi; \
	t=test/reject/superclass_mismatch.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/s.c" >"$$tmp/s.out" 2>&1; then \
	  echo "reject-test: FAIL (#4309: a class reopened with another superclass compiled)"; ok=0; \
	else grep -q "superclass mismatch for class Thing" "$$tmp/s.out" || \
	  { echo "reject-test: FAIL (#4309: rejected without saying why)"; sed -n 1,5p "$$tmp/s.out"; ok=0; }; fi; \
	for t in $(patsubst test/reject/%.rb,%,$(shell grep -l '^\# spinel: reject-constant-kind$$' test/reject/*.rb)); do \
	  if $(SPINEL) "test/reject/$$t.rb" -c --no-line-map -o "$$tmp/$$t.c" >"$$tmp/$$t.out" 2>&1; then \
	    echo "reject-test: FAIL (#4318: $$t compiled)"; ok=0; \
	  else grep -Eq "is not a (class|module)" "$$tmp/$$t.out" || \
	    { echo "reject-test: FAIL (#4318: $$t rejected without saying why)"; sed -n 1,3p "$$tmp/$$t.out"; ok=0; }; fi; \
	done; \
	t=test/reject/const_get_runtime_name.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/cg.c" >"$$tmp/cg.out" 2>&1; then \
	  echo "reject-test: FAIL (a const_get with a run-time name on a class value compiled)"; ok=0; \
	else grep -q "const_get with a name known only at run time" "$$tmp/cg.out" || \
	  { echo "reject-test: FAIL (a run-time const_get refused without saying why)"; sed -n 1,5p "$$tmp/cg.out"; ok=0; }; fi; \
	t=test/reject/load_path_assign.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/lp.c" >"$$tmp/lp.out" 2>&1; then \
	  echo "reject-test: FAIL (an assignment to the read-only \$$LOAD_PATH compiled)"; ok=0; \
	else grep -q "it is a read-only variable" "$$tmp/lp.out" || \
	  { echo "reject-test: FAIL (an assignment to \$$LOAD_PATH refused without saying why)"; sed -n 1,5p "$$tmp/lp.out"; ok=0; }; fi; \
	for t in test/reject/load_path_alias.rb test/reject/load_path_alias_from.rb; do \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/la.c" >"$$tmp/la.out" 2>&1; then \
	  echo "reject-test: FAIL ($$t: an alias between \$$LOAD_PATH and the program's own global compiled)"; ok=0; \
	else grep -q "names the runtime's own Array" "$$tmp/la.out" || \
	  { echo "reject-test: FAIL ($$t: an alias of \$$LOAD_PATH refused without saying why)"; sed -n 1,5p "$$tmp/la.out"; ok=0; }; fi; \
	done; \
	for t in test/reject/macro_*.rb; do \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/mc.c" >"$$tmp/mc.out" 2>&1; then \
	  echo "reject-test: FAIL ($$t: a macro over state or a name it cannot compute was expanded)"; ok=0; \
	else pat="unsupported send with a runtime method name|unsupported .*CallNode .(module_eval|class_eval|const_set).|no class in the program defines"; \
	  grep -q '^# spinel: reject-define-method-name$$' "$$t" && pat="define_method with a non-literal name|define_method in a method body is supported only"; \
	  grep -qE "$$pat" "$$tmp/mc.out" || \
	  { echo "reject-test: FAIL ($$t: refused without saying why)"; sed -n 1,5p "$$tmp/mc.out"; ok=0; }; fi; \
	done; \
	for t in test/reject/class_eval_static_*.rb; do \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/ce.c" >"$$tmp/ce.out" 2>&1; then \
	  echo "reject-test: FAIL ($$t: a class_eval string that reads differently spliced was grafted)"; ok=0; \
	else grep -qE "unsupported .*CallNode .class_eval." "$$tmp/ce.out" || \
	  { echo "reject-test: FAIL ($$t: refused without saying why)"; sed -n 1,5p "$$tmp/ce.out"; ok=0; }; fi; \
	done; \
	t=test/reject/def_delegators_splat.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/dd.c" >"$$tmp/dd.out" 2>&1; then \
	  echo "reject-test: FAIL (a def_delegators the parser could not rewrite compiled)"; ok=0; \
	else grep -q "def_delegators with arguments other than a literal symbol list" "$$tmp/dd.out" || \
	  { echo "reject-test: FAIL (a def_delegators refused without saying why)"; sed -n 1,5p "$$tmp/dd.out"; ok=0; }; fi; \
	t=test/reject/recursive_default_reads_block.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/rd.c" >"$$tmp/rd.out" 2>&1; then \
	  echo "reject-test: FAIL (a recursive default reading the block compiled)"; ok=0; \
	else grep -q "calls \`m\` again with that argument omitted" "$$tmp/rd.out" || \
	  { echo "reject-test: FAIL (a recursive default refused without saying why)"; sed -n 1,5p "$$tmp/rd.out"; ok=0; }; fi; \
	t=test/reject/ffi_ptr_ruby_object.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/fp.c" >"$$tmp/fp.out" 2>&1; then \
	  echo "reject-test: FAIL (a Ruby object passed to an ffi pointer slot compiled)"; ok=0; \
	else grep -q "a Ruby object has no C address" "$$tmp/fp.out" || \
	  { echo "reject-test: FAIL (an ffi pointer slot refused a Ruby object without saying why)"; sed -n 1,5p "$$tmp/fp.out"; ok=0; }; fi; \
	t=test/reject/class_eval_on_class_in_method.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/ce.c" >"$$tmp/ce.out" 2>&1; then \
	  echo "reject-test: FAIL (a Class.class_eval inside a method compiled)"; ok=0; \
	else grep -q "methods are added to Class only by a top-level" "$$tmp/ce.out" || \
	  { echo "reject-test: FAIL (a Class.class_eval inside a method refused without saying why)"; sed -n 1,5p "$$tmp/ce.out"; ok=0; }; fi; \
	t=test/reject/class_eval_on_class_with_params.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/cp.c" >"$$tmp/cp.out" 2>&1; then \
	  echo "reject-test: FAIL (a Class.class_eval with block parameters compiled)"; ok=0; \
	else grep -q "only with a literal block and no block parameters or arguments" "$$tmp/cp.out" || \
	  { echo "reject-test: FAIL (a Class.class_eval with block parameters refused without saying why)"; sed -n 1,5p "$$tmp/cp.out"; ok=0; }; fi; \
	t=test/reject/class_reopen_reserved_name.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/cr.c" >"$$tmp/cr.out" 2>&1; then \
	  echo "reject-test: FAIL (a program declaring Class__reopen compiled)"; ok=0; \
	else grep -q "Class__reopen is reserved" "$$tmp/cr.out" || \
	  { echo "reject-test: FAIL (a program declaring Class__reopen refused without saying why)"; sed -n 1,5p "$$tmp/cr.out"; ok=0; }; fi; \
	t=test/reject/instance_exec_refusal_moved_scope.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/ie.c" >"$$tmp/ie.out" 2>&1; then \
	  echo "reject-test: FAIL (ObjectSpace in an instance_exec block compiled)"; ok=0; \
	else grep -q "1 refusal," "$$tmp/ie.out" || \
	  { echo "reject-test: FAIL (a refusal in an instance_exec block left its method moved, and a later call was refused too)"; sed -n 1,5p "$$tmp/ie.out"; ok=0; }; fi; \
	t=test/reject/method_of_builtin_module.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/mb.c" >"$$tmp/mb.out" 2>&1; then \
	  echo "reject-test: FAIL (a Method of a builtin module function compiled)"; ok=0; \
	else grep -q "ENV.method(:each) is not supported: a Method object of a builtin module" "$$tmp/mb.out" || \
	  { echo "reject-test: FAIL (a Method of a builtin module function refused without saying why)"; sed -n 1,5p "$$tmp/mb.out"; ok=0; }; fi; \
	t=test/reject/method_of_package_native_func.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/mn.c" >"$$tmp/mn.out" 2>&1; then \
	  echo "reject-test: FAIL (a Method of a package native_func compiled)"; ok=0; \
	else grep -q "Base64.method(:strict_decode64) is not supported: a Method object of a package's native function" "$$tmp/mn.out" || \
	  { echo "reject-test: FAIL (a Method of a package native_func refused without saying why)"; sed -n 1,5p "$$tmp/mn.out"; ok=0; }; fi; \
	for t in test/reject/compare_by_identity_chained*.rb; do \
	  if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/cbi.c" >"$$tmp/cbi.out" 2>&1; then \
	    echo "reject-test: FAIL ($$t: a call chained onto compare_by_identity compiled)"; ok=0; \
	  else grep -q "unsupported Hash#compare_by_identity" "$$tmp/cbi.out" || \
	    { echo "reject-test: FAIL ($$t: refused without saying why)"; sed -n 1,5p "$$tmp/cbi.out"; ok=0; }; fi; \
	done; \
	for spec in "native_slot:instance variable write to a receiver without a writable slot" \
	            "struct_slot:instance_variable_set to an ivar absent from the fixed object layout"; do \
	  t=test/reject/object_method_ivar_$${spec%%:*}.rb; why=$${spec#*:}; \
	  if $(SPINEL) "$$t" -c -o "$$tmp/ivp.c" >"$$tmp/ivp.out" 2>&1; then \
	    echo "reject-test: FAIL ($$t compiled)"; ok=0; \
	  else grep -qF "unsupported $$why" "$$tmp/ivp.out" || \
	    { echo "reject-test: FAIL ($$t refused without saying why)"; cat "$$tmp/ivp.out"; ok=0; }; fi; \
	done; \
	t=test/reject/bare_const_unreachable_const_missing.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/bcn.c" >"$$tmp/bcn.out" 2>&1; then \
	  echo "reject-test: FAIL (an unreachable bare constant compiled beside a const_missing that would take the miss)"; ok=0; \
	else grep -q "uninitialized constant B::X (NameError): the program defines it only as A::X" "$$tmp/bcn.out" || \
	  { echo "reject-test: FAIL (an unreachable bare constant refused without saying why)"; sed -n 1,5p "$$tmp/bcn.out"; ok=0; }; fi; \
	for t in test/reject/systemcallerror_subclass_errno_const*.rb; do \
	  if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/sce.c" >"$$tmp/sce.out" 2>&1; then \
	    echo "reject-test: FAIL ($$t: an Errno constant in a subclass of SystemCallError compiled)"; ok=0; \
	  else grep -q "an Errno constant defined in a subclass of SystemCallError" "$$tmp/sce.out" || \
	    { echo "reject-test: FAIL ($$t: refused without saying why)"; sed -n 1,5p "$$tmp/sce.out"; ok=0; }; fi; \
	done; \
	for t in test/reject/object_receiver_include*.rb; do \
	  if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/ori.c" >"$$tmp/ori.out" 2>&1; then \
	    echo "reject-test: FAIL ($$t: an include into Object through an explicit receiver compiled)"; ok=0; \
	  else grep -q "Object.include(...) is not supported by AOT compilation" "$$tmp/ori.out" || \
	    { echo "reject-test: FAIL ($$t: refused without saying why)"; sed -n 1,5p "$$tmp/ori.out"; ok=0; }; fi; \
	done; \
	t=test/reject/dynamic_send_then_refusal.rb; \
	$(SPINEL) "$$t" -c --no-line-map -o "$$tmp/ds.c" >"$$tmp/ds.out" 2>&1; st=$$?; \
	if [ $$st -ne 1 ] || ! grep -q "1 refusal," "$$tmp/ds.out"; then \
	  echo "reject-test: FAIL (a refusal after a dynamic send's probed arms did not report cleanly, exit $$st)"; sed -n 1,5p "$$tmp/ds.out"; ok=0; fi; \
	for t in $(shell grep -l '^\# spinel: reject-syntax: ' test/reject/*.rb); do \
	  why=$$(sed -n 's/^# spinel: reject-syntax: //p' "$$t"); \
	  if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/sy.c" >"$$tmp/sy.out" 2>&1; then \
	    echo "reject-test: FAIL ($$t compiled: CRuby rejects it as a SyntaxError)"; ok=0; \
	  else grep -qF "$$why" "$$tmp/sy.out" || \
	    { echo "reject-test: FAIL ($$t refused without saying why)"; sed -n 1,5p "$$tmp/sy.out"; ok=0; }; fi; \
	done; \
	for t in $(shell grep -l '^\# spinel: reject-encode: ' test/reject/*.rb); do \
	  why=$$(sed -n 's/^# spinel: reject-encode: //p' "$$t"); \
	  if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/en.c" >"$$tmp/en.out" 2>&1; then \
	    echo "reject-test: FAIL ($$t compiled: an encode argument the runtime does not read)"; ok=0; \
	  else grep -qF "$$why" "$$tmp/en.out" || \
	    { echo "reject-test: FAIL ($$t refused without saying why)"; sed -n 1,5p "$$tmp/en.out"; ok=0; }; fi; \
	done; \
	for t in $(shell grep -l '^\# spinel: reject-conversion: ' test/reject/*.rb); do \
	  why=$$(sed -n 's/^# spinel: reject-conversion: //p' "$$t"); \
	  if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/co.c" >"$$tmp/co.out" 2>&1; then \
	    echo "reject-test: FAIL ($$t compiled: a value no conversion keeps went into its slot)"; ok=0; \
	  else grep -qF "$$why" "$$tmp/co.out" || \
	    { echo "reject-test: FAIL ($$t refused without saying why)"; sed -n 1,5p "$$tmp/co.out"; ok=0; }; fi; \
	done; \
	for t in $(shell grep -l '^\# spinel: reject-lazy: ' test/reject/*.rb); do \
	  why=$$(sed -n 's/^# spinel: reject-lazy: //p' "$$t"); \
	  if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/lz.c" >"$$tmp/lz.out" 2>&1; then \
	    echo "reject-test: FAIL ($$t compiled: a lazy chain held outside a local has no value at run time)"; ok=0; \
	  else grep -qF "$$why" "$$tmp/lz.out" || \
	    { echo "reject-test: FAIL ($$t refused without saying why)"; sed -n 1,5p "$$tmp/lz.out"; ok=0; }; fi; \
	done; \
	for t in $(shell grep -l '^\# spinel: reject-subclass: ' test/reject/*.rb); do \
	  why=$$(sed -n 's/^# spinel: reject-subclass: //p' "$$t"); \
	  if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/sb.c" >"$$tmp/sb.out" 2>&1; then \
	    echo "reject-test: FAIL ($$t compiled: a subclass of a builtin has none of its parent's methods)"; ok=0; \
	  else grep -qF "$$why" "$$tmp/sb.out" || \
	    { echo "reject-test: FAIL ($$t refused without saying why)"; sed -n 1,5p "$$tmp/sb.out"; ok=0; }; fi; \
	done; \
	t=test/reject/setter_symbol_block_builtin.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/ssb.c" >"$$tmp/ssb.out" 2>&1; then \
	  echo "reject-test: FAIL (a setter Symbol as a builtin's block compiled)"; ok=0; \
	else grep -q "setter Symbol" "$$tmp/ssb.out" || \
	  { echo "reject-test: FAIL (a setter Symbol as a builtin's block refused without saying why)"; sed -n 1,5p "$$tmp/ssb.out"; ok=0; }; fi; \
	t=test/reject/io_popen.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/pop.c" >"$$tmp/pop.out" 2>&1; then \
	  echo "reject-test: FAIL (IO.popen compiled into a run-time NoMethodError)"; ok=0; \
	else grep -q "IO.popen is not supported" "$$tmp/pop.out" || \
	  { echo "reject-test: FAIL (IO.popen refused without saying why)"; sed -n 1,5p "$$tmp/pop.out"; ok=0; }; fi; \
	t=test/reject/unsupported_node_kind.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/unk.c" >"$$tmp/unk.out" 2>&1; then \
	  echo "reject-test: FAIL (a flip-flop compiled)"; ok=0; \
	else grep -qF "FlipFlopNode at $$t:5:8" "$$tmp/unk.out" && grep -qF "MatchLastLineNode at $$t:10:8" "$$tmp/unk.out" || \
	  { echo "reject-test: FAIL (an unsupported node kind refused without naming it)"; sed -n 1,5p "$$tmp/unk.out"; ok=0; }; fi; \
	for t in $(shell grep -l '^\# spinel: reject-time-parse: ' test/reject/*.rb); do \
	  why=$$(sed -n 's/^# spinel: reject-time-parse: //p' "$$t"); \
	  if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/tp.c" >"$$tmp/tp.out" 2>&1; then \
	    echo "reject-test: FAIL ($$t compiled into a run-time NoMethodError)"; ok=0; \
	  else grep -qF "$$why" "$$tmp/tp.out" || \
	    { echo "reject-test: FAIL ($$t refused without saying why)"; sed -n 1,5p "$$tmp/tp.out"; ok=0; }; fi; \
	done; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "reject-test: pass"; else exit 1; fi

# ---- Minor-mark leg (#4311) ----
# The generational mark is the default (2026-09-12), so the suite runs under
# it; this leg keeps the other mode honest too. Each program here is built to
# catch a missed write barrier -- a young value stored into a long-lived
# thread-local map, held only by the map between the write and the read --
# and runs with the mark on and off, then under the verifier with stress.
# It costs a fifth of a second, and it is the leg that was missing when a
# barrier pointed at the wrong object shipped.
# One leg per barrier gap that shipped. A single program was what this target
# ran when a store into a capture cell shipped with no barrier at all, so a
# fix here adds its reproducer to the list rather than testing by hand.
# The gc-minor header marker now supplies that list.
# SPINEL_GC_PHASES only reports; it must not change what a program computes, and
# it must say nothing at all when it is off. Both halves are the contract, and
# neither is visible to the ordinary harness, which cannot vary the environment
# per test.
gc-phases-test: $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB) $(SPINEL_TIMEOUT)
	@tmp=$$(mktemp -d /tmp/spinel-gcph.XXXXXX); ok=1; \
	src=test/gc_minor_thread_local_slot.rb; \
	$(SPINEL) "$$src" -o "$$tmp/m" >"$$tmp/cc.out" 2>&1; rc=$$?; \
	[ $$rc -eq 0 ] || \
	  { echo "gc-phases-test: FAIL (compile, exit $$rc)"; tail -5 "$$tmp/cc.out"; rm -rf "$$tmp"; exit 1; }; \
	$(TIMEOUT60) "$$tmp/m" > "$$tmp/off.out" 2> "$$tmp/off.err"; \
	SPINEL_GC_PHASES=1 $(TIMEOUT60) "$$tmp/m" > "$$tmp/on.out" 2> "$$tmp/on.err"; \
	if ! cmp -s "$$tmp/off.out" "$$tmp/on.out"; then \
	  echo "gc-phases-test: FAIL (stdout differs with the flag set)"; \
	  diff -u "$$tmp/off.out" "$$tmp/on.out" | head -10; ok=0; fi; \
	if [ -s "$$tmp/off.err" ]; then \
	  echo "gc-phases-test: FAIL (wrote to stderr with the flag unset)"; \
	  head -3 "$$tmp/off.err"; ok=0; fi; \
	if ! grep -q '^\[gcph\] mark ' "$$tmp/on.err"; then \
	  echo "gc-phases-test: FAIL (no [gcph] phase line with the flag set)"; ok=0; fi; \
	if ! grep -q '^\[gcph\] mark: ' "$$tmp/on.err"; then \
	  echo "gc-phases-test: FAIL (no [gcph] mark split with the flag set)"; ok=0; fi; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "gc-phases-test: pass"; else exit 1; fi

# SPINEL_GC_STRESS=2 collects at every allocation, poisons what dies and keeps
# it out of reuse, so an object the roots lost reads back as 0xdb and stops the
# next mark instead of answering right by luck. The host loses an object and a
# string on purpose: it must run to the end without the level and at level 1,
# and at level 2 print the poison and abort naming the root phase, with a
# threshold floor asked for beside it too: the level is over the floors. Then the
# other half of the contract: programs that root what they use answer the same
# at level 2, alone and beside the full verifier, on both runtimes. A
# promote_* program is compiled in the mode its answer is defined in. Each
# program runs in tools/gc_stress_one.sh, one per core: one after another,
# the 280 of them were the gate's last leg running alone.
GC_STRESS_TESTS = $(shell grep -l '^\# spinel: gc-stress$$' test/*.rb)
gc-stress-test: $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB) $(SPINEL_TIMEOUT)
	@tmp=$$(mktemp -d /tmp/spinel-gcstress.XXXXXX); ok=1; \
	if $(CC) -O1 -w -Ilib test/gc-stress/lost.c $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/lost" 2>"$$tmp/cc.err"; then \
	  for lv in 0 1; do \
	    SPINEL_GC_STRESS=$$lv $(TIMEOUT60) "$$tmp/lost" > "$$tmp/out" 2>&1; rc=$$?; \
	    if [ $$rc -ne 0 ] || ! cmp -s "$$tmp/out" test/gc-stress/expected; then \
	      echo "gc-stress-test: FAIL (SPINEL_GC_STRESS=$$lv: the host did not run to the end, exit $$rc)"; \
	      diff -u test/gc-stress/expected "$$tmp/out" | head -10; ok=0; fi; \
	  done; \
	  for kb in 0 64; do \
	    SPINEL_GC_THRESHOLD_KB=$$kb SPINEL_GC_STRESS=2 $(TIMEOUT60) "$$tmp/lost" > "$$tmp/out" 2> "$$tmp/err"; rc=$$?; \
	    if [ $$rc -eq 0 ]; then echo "gc-stress-test: FAIL (the mark took a freed object, SPINEL_GC_THRESHOLD_KB=$$kb)"; ok=0; fi; \
	    if ! cmp -s "$$tmp/out" test/gc-stress/expected_stress; then \
	      echo "gc-stress-test: FAIL (a freed object or string read back unpoisoned, SPINEL_GC_THRESHOLD_KB=$$kb)"; \
	      diff -u test/gc-stress/expected_stress "$$tmp/out" | head -10; ok=0; fi; \
	    if ! grep -q 'SPINEL_GC_STRESS: the mark reached a freed slot' "$$tmp/err" || ! grep -q 'phase = root' "$$tmp/err"; then \
	      echo "gc-stress-test: FAIL (no report naming the root phase, SPINEL_GC_THRESHOLD_KB=$$kb)"; head -5 "$$tmp/err"; ok=0; fi; \
	  done; \
	else echo "gc-stress-test: FAIL (host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	printf '%s\n' $(GC_STRESS_TESTS) | \
	  xargs -P $(NPROC) -n 1 sh tools/gc_stress_one.sh $(SPINEL) $(SPINEL_TIMEOUT) > "$$tmp/runs" 2>&1 || ok=0; \
	cat "$$tmp/runs"; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "gc-stress-test: pass"; else exit 1; fi

# --gc=none: the program answers as with the collector, and the collector
# (sp_gc_collect and what only it reaches) is not in the binary.
# The program answers as with the collector, and the binary holds neither
# the collector nor the bookkeeping only a collection reads: the root
# stack's slow push, the write barrier's slow path and the mark (#10699).
gc-none-test: $(SPINEL) $(SP_RT_NOGC_LIB) $(SPINEL_TIMEOUT)
	@tmp=$$(mktemp -d /tmp/spinel-gcnone.XXXXXX); ok=1; \
	$(SPINEL) --gc=none test/gc_none_alloc.rb -o "$$tmp/t" >"$$tmp/cc.out" 2>&1 || { echo "gc-none-test: FAIL (compile)"; tail -5 "$$tmp/cc.out"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  $(TIMEOUT60) "$$tmp/t" > "$$tmp/out" 2>&1; cmp -s "$$tmp/out" test/gc_none_alloc.rb.expected || { echo "gc-none-test: FAIL (output)"; diff test/gc_none_alloc.rb.expected "$$tmp/out" | head -5; ok=0; }; \
	  if command -v nm >/dev/null 2>&1; then \
	    for s in sp_gc_collect sp_gc_mark sp_gc_root_push_slow sp_gc_wb_slow sp_gc_pin_remembered_slow; do \
	      nm "$$tmp/t" | grep -q " $$s$$" && { echo "gc-none-test: FAIL ($$s is still linked)"; ok=0; }; \
	    done; \
	  fi; \
	fi; \
	rm -rf "$$tmp"; if [ $$ok -eq 1 ]; then echo "gc-none-test: pass"; else exit 1; fi

# Small-target switches (32-bit MCUs, where the runtime's flash and static RAM
# are the budget). --no-bigint: a loop accumulator stays Integer and raises on
# overflow, nothing in the binary is the bigint runtime, a literal that can
# only be a Bignum is refused at its line, and the switch refuses to pair with
# promote. SP_NO_ALLOC_REPORT: the generated TU's report tags compile to nothing, so a
# TU compiled with it references no reporter symbol, and sp_alloc.c compiled
# with it defines none (no counters, no type-name table, no constructor).
no-bigint-test: $(SPINEL) $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@tmp=$$(mktemp -d /tmp/spinel-nobig.XXXXXX); ok=1; d=test/small-target; \
	$(SPINEL) --no-bigint $$d/no_bigint_loop.rb -o "$$tmp/t" >"$$tmp/cc.out" 2>&1 || { echo "no-bigint-test: FAIL (compile)"; tail -5 "$$tmp/cc.out"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  $(TIMEOUT60) "$$tmp/t" > "$$tmp/out" 2>&1; cmp -s "$$tmp/out" $$d/no_bigint_loop.rb.expected || { echo "no-bigint-test: FAIL (output)"; diff $$d/no_bigint_loop.rb.expected "$$tmp/out" | head -5; ok=0; }; \
	  if command -v nm >/dev/null 2>&1; then \
	    nm "$$tmp/t" | grep -q ' sp_bigint_' && { echo "no-bigint-test: FAIL (bigint runtime still linked)"; nm "$$tmp/t" | grep ' sp_bigint_' | head -3; ok=0; }; \
	  fi; \
	fi; \
	$(SPINEL) --no-bigint $$d/no_bigint_literal.rb -o "$$tmp/l" >"$$tmp/l.out" 2>&1 && { echo "no-bigint-test: FAIL (Bignum literal compiled)"; ok=0; }; \
	grep -q 'no_bigint_literal.rb:4: --no-bigint' "$$tmp/l.out" || { echo "no-bigint-test: FAIL (literal refusal not at its line)"; head -3 "$$tmp/l.out"; ok=0; }; \
	$(SPINEL) --no-bigint --int-overflow=promote $$d/no_bigint_loop.rb -o "$$tmp/p" >/dev/null 2>&1; \
	[ $$? -eq 2 ] || { echo "no-bigint-test: FAIL (--no-bigint with promote accepted)"; ok=0; }; \
	rm -rf "$$tmp"; if [ $$ok -eq 1 ]; then echo "no-bigint-test: pass"; else exit 1; fi

no-alloc-report-test: $(SPINEL)
	@tmp=$$(mktemp -d /tmp/spinel-noar.XXXXXX); ok=1; \
	$(SPINEL) test/small-target/no_alloc_report.rb -S > "$$tmp/t.c" 2>"$$tmp/cc.out" || { echo "no-alloc-report-test: FAIL (emit)"; tail -5 "$$tmp/cc.out"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  $(CC) $(COPT) -w -c -DSP_NO_ALLOC_REPORT -Ilib -Ilib/regexp "$$tmp/t.c" -o "$$tmp/t.o" 2>"$$tmp/t.err" || { echo "no-alloc-report-test: FAIL (TU compile)"; head -5 "$$tmp/t.err"; ok=0; }; \
	  [ $$ok -eq 1 ] && nm "$$tmp/t.o" | grep -q 'sp_alloc_report' && { echo "no-alloc-report-test: FAIL (TU references the reporter)"; ok=0; }; \
	  $(CC) $(COPT) -w -c -DSP_NO_ALLOC_REPORT -Ilib -Ilib/regexp lib/sp_alloc.c -o "$$tmp/a.o" 2>"$$tmp/a.err" || { echo "no-alloc-report-test: FAIL (sp_alloc.c compile)"; head -5 "$$tmp/a.err"; ok=0; }; \
	  [ $$ok -eq 1 ] && nm "$$tmp/a.o" | grep -q 'sp_alloc_report\|sp_alloc_stats' && { echo "no-alloc-report-test: FAIL (sp_alloc.c still defines the reporter)"; nm "$$tmp/a.o" | grep 'sp_alloc_report\|sp_alloc_stats' | head -3; ok=0; }; \
	fi; \
	rm -rf "$$tmp"; if [ $$ok -eq 1 ]; then echo "no-alloc-report-test: pass"; else exit 1; fi

# A loop whose only allocations are a Bignum operation's (sp_gc_alloc_nogc,
# which may not collect: the operands are temporaries nothing roots) asks
# the loop's back-edge to collect (sp_gc_poll_request): 200000 rounds
# collected once, at exit, and its memory grew with the rounds (#11106).
gc-nogc-poll-test: $(SPINEL) $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@tmp=$$(mktemp -d /tmp/spinel-gcpoll.XXXXXX); \
	$(SPINEL) test/gc_bignum_loop_collects.rb -o "$$tmp/p" >"$$tmp/cc.out" 2>&1 || \
	  { echo "gc-nogc-poll-test: FAIL (compile)"; tail -5 "$$tmp/cc.out"; rm -rf "$$tmp"; exit 1; }; \
	SPINEL_GC_STATS=1 $(TIMEOUT60) "$$tmp/p" > "$$tmp/out" 2> "$$tmp/err"; \
	n=$$(grep -o '[0-9]* collections' "$$tmp/err" | tail -1 | cut -d' ' -f1); \
	cmp -s "$$tmp/out" test/gc_bignum_loop_collects.rb.expected || \
	  { echo "gc-nogc-poll-test: FAIL (the answer changed)"; rm -rf "$$tmp"; exit 1; }; \
	[ "$${n:-0}" -ge 10 ] || \
	  { echo "gc-nogc-poll-test: FAIL ($${n:-0} collections over 200000 rounds of Bignums: the back-edge ran none)"; rm -rf "$$tmp"; exit 1; }; \
	rm -rf "$$tmp"; echo "gc-nogc-poll-test: pass ($$n collections)"

# A String parameter that a lifted proc also captures: the capture once held
# the CALLER's slot, which for the stack shape is not a GC object, and marking
# it read a header off the stack (#4391). Run under GC stress because the fault
# needs a collection while the proc is live -- with stress that is every
# allocation, which makes it deterministic; without it the program is quiet.
# ---- puts from several threads lands whole lines ----
# The text and the newline used to be two stdio calls, and another worker's
# puts could land between them. The interleaving of whole lines is free to
# vary, so the check is by shape: every line is W/I and there are 8 x 300.
thread-puts-test: $(SPINEL) $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@tmp=$$(mktemp -d /tmp/spinel-tputs.XXXXXX); ok=1; \
	$(SPINEL) test/threads/puts_lines_atomic.rb -o "$$tmp/p" >"$$tmp/cc.out" 2>&1; rc=$$?; \
	[ $$rc -eq 0 ] || \
	  { echo "thread-puts-test: FAIL (compile, exit $$rc)"; tail -5 "$$tmp/cc.out"; rm -rf "$$tmp"; exit 1; }; \
	for r in 1 2 3; do \
	  $(TIMEOUT60) "$$tmp/p" > "$$tmp/out" 2>/dev/null || { echo "thread-puts-test: FAIL (crashed or timed out)"; ok=0; }; \
	  n=$$(wc -l < "$$tmp/out"); bad=$$(grep -vcE '^[0-7]/[0-9]+$$' "$$tmp/out"); \
	  [ "$$n" -eq 2400 ] && [ "$$bad" -eq 0 ] || { echo "thread-puts-test: FAIL (run $$r: $$n lines, $$bad malformed)"; grep -vE '^[0-7]/[0-9]+$$' "$$tmp/out" | head -3; ok=0; }; \
	done; \
	$(SPINEL) test/threads/ffi_blocking_under_gc.rb -o "$$tmp/f" >"$$tmp/cc.out" 2>&1; rc=$$?; \
	[ $$rc -eq 0 ] || \
	  { echo "thread-puts-test: FAIL (ffi blocking: compile, exit $$rc)"; tail -5 "$$tmp/cc.out"; rm -rf "$$tmp"; exit 1; }; \
	for r in 1 2; do \
	  SPINEL_GC_STRESS=1 $(TIMEOUT60) "$$tmp/f" > "$$tmp/fout" 2>/dev/null || { echo "thread-puts-test: FAIL (ffi blocking: crashed or timed out under GC stress)"; ok=0; }; \
	  grep -q '^\[177, 177, 177, 177, 177, 177\]$$' "$$tmp/fout" || { echo "thread-puts-test: FAIL (ffi blocking: a value held across the call was lost)"; head -3 "$$tmp/fout"; ok=0; }; \
	done; \
	$(SPINEL) test/threads/fiber_stack_overflow.rb -o "$$tmp/s" >"$$tmp/cc.out" 2>&1; rc=$$?; \
	[ $$rc -eq 0 ] || \
	  { echo "thread-puts-test: FAIL (fiber stack overflow: compile, exit $$rc)"; tail -5 "$$tmp/cc.out"; rm -rf "$$tmp"; exit 1; }; \
	$(TIMEOUT60) "$$tmp/s" > "$$tmp/sout" 2> "$$tmp/serr"; rc=$$?; \
	[ $$rc -eq 1 ] || { echo "thread-puts-test: FAIL (fiber stack overflow: not an uncaught raise, rc=$$rc)"; ok=0; }; \
	grep -qx 'stack level too deep (SystemStackError)' "$$tmp/serr" || { echo "thread-puts-test: FAIL (fiber stack overflow: not raised as SystemStackError)"; head -3 "$$tmp/serr"; ok=0; }; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "thread-puts-test: pass"; else exit 1; fi

byref-capture-test: $(SPINEL) $(RBS_EXTRACT_BIN) $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@tmp=$$(mktemp -d /tmp/spinel-byrefcap.XXXXXX); ok=1; \
	$(SPINEL) test/rbs-seed/byref_capture_scan.rb --rbs test/rbs-seed/sig -o "$$tmp/b" >"$$tmp/cc.out" 2>&1; rc=$$?; \
	[ $$rc -eq 0 ] || \
	  { echo "byref-capture-test: FAIL (compile, exit $$rc)"; tail -5 "$$tmp/cc.out"; rm -rf "$$tmp"; exit 1; }; \
	SPINEL_GC_STRESS=1 $(TIMEOUT60) "$$tmp/b" > "$$tmp/out" 2>/dev/null || \
	  { echo "byref-capture-test: FAIL (crashed or timed out under GC stress)"; ok=0; }; \
	cmp -s "$$tmp/out" test/rbs-seed/byref_capture_scan.expected || \
	  { echo "byref-capture-test: FAIL (output differs)"; diff -u test/rbs-seed/byref_capture_scan.expected "$$tmp/out" | head -5; ok=0; }; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "byref-capture-test: pass"; else exit 1; fi

# ---- Allocation locality: the same graph, laid down by 1 worker or by N ----
# test/gc_locality_build.rb answers what the mark split in #4384 left open. The
# root walk is 0.000 s at every worker count, so the mark's rise with workers
# is the trace; this separates "who allocated the graph" from "who marks it" by
# holding the second still and varying the first. Measured on the ladder in its
# header, the per-object trace cost is set by the number of workers that
# ALLOCATED -- 3.74 ns at one, 5.56 at two, and flat out to sixteen.
#
# What is gated here is the correctness half of that, which is worth having on
# its own: a graph built across N workers must BE the graph built by one. The
# checksum is over the whole structure, so a node allocated on one worker and
# published to another without the store being seen -- or a slot recycled while
# still reachable -- changes it. That is the shape of three of the defects this
# workload family has found, and none of them crashed.
#
# The collection floor is here for the same reason as in threaded-render-test:
# an arm that stops collecting still prints the right checksum and defends
# nothing. The marks-per-collection floor beside it asks whether the graph is
# held live, which is a question about the FULL mark: that probe runs with
# SPINEL_GC_MINOR=0, since a minor cycle walks the young objects plus the
# remembered set and would answer a much smaller number for the same graph.
#
# LOCALITY_CHURN is NOT varied per arm, and that is deliberate twice over. It
# is what decides how many workers a cell really runs -- the pool grows toward
# one worker per live green thread, so SPINEL_WORKERS is a cap and the churn
# count is the demand -- and the program's default of 8 is what makes the W=8
# arm below an eight-worker run rather than a six-worker one. Holding it equal
# across the arms is also what lets every arm be compared against ONE expected
# file: it is part of the answer, so varying it per cell would mean either a
# file per cell or dropping it from the comparison, and it is the wrong thing
# to drop.
GC_LOCALITY_SRC := test/gc_locality_build.rb

gc-locality-test: $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB) $(SPINEL_TIMEOUT)
	@tmp=$$(mktemp -d /tmp/spinel-gcloc.XXXXXX); ok=1; \
	$(SPINEL) $(GC_LOCALITY_SRC) -o "$$tmp/l" >"$$tmp/cc.out" 2>&1; rc=$$?; \
	[ $$rc -eq 0 ] || \
	  { echo "gc-locality-test: FAIL (compile, exit $$rc)"; tail -5 "$$tmp/cc.out"; rm -rf "$$tmp"; exit 1; }; \
	for b in 1 2 4; do \
	  for w in 1 8; do \
	    LOCALITY_BUILD=$$b SPINEL_WORKERS=$$w $(TIMEOUT60) "$$tmp/l" > "$$tmp/out.$$b.$$w" 2>/dev/null || \
	      { echo "gc-locality-test: FAIL (build=$$b W=$$w: exited non-zero)"; ok=0; continue; }; \
	    cmp -s "$$tmp/out.$$b.$$w" $(GC_LOCALITY_SRC).expected || \
	      { echo "gc-locality-test: FAIL (build=$$b W=$$w changed the answer: that arm is not the same graph)"; \
	        diff -u $(GC_LOCALITY_SRC).expected "$$tmp/out.$$b.$$w" | head -6; ok=0; }; \
	  done; \
	done; \
	SPINEL_WORKERS=8 LOCALITY_BUILD=4 SPINEL_GC_PHASES=1 SPINEL_GC_MINOR=0 $(TIMEOUT60) "$$tmp/l" >/dev/null 2> "$$tmp/ph.err"; \
	colls=$$(sed -n 's/^\[gc\] \([0-9]*\) collections.*/\1/p' "$$tmp/ph.err" | tail -1); \
	marked=$$(sed -n 's/^\[gcph\] marked \([0-9]*\) objs.*/\1/p' "$$tmp/ph.err" | tail -1); \
	[ -n "$$colls" ] && [ -n "$$marked" ] || \
	  { echo "gc-locality-test: FAIL (no [gc]/[gcph] line under SPINEL_GC_PHASES)"; ok=0; colls=0; marked=0; }; \
	[ "$$colls" -ge 8 ] || \
	  { echo "gc-locality-test: FAIL (only $$colls collections: the churn stopped reaching the collector)"; ok=0; }; \
	awk -v m="$$marked" -v c="$$colls" 'BEGIN{exit !(c > 0 && m / c > 5000)}' || \
	  { echo "gc-locality-test: FAIL (mark walks $$marked objs over $$colls collections: the graph is not being held live)"; ok=0; }; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "gc-locality-test: pass"; else exit 1; fi

# ---- The threaded render benchmark, as a correctness gate (#4384) ----
# benchmark/bm_threaded_render.rb is the only workload in the tree that runs
# the collector under real concurrency: 32 green threads, each holding a
# request's whole render live across a Thread.pass. Everything the threaded
# collector does that the single-threaded one does not -- the parallel slot
# sweep, the per-worker string budget, the root walk over another worker's
# fibers -- is on that path, and three of the last defects found there were
# silent wrong answers rather than crashes.
#
# So the benchmark is run here for its ANSWER, not its time. The digests are
# position-sensitive and fixed by each thread's index, so they do not depend
# on the interleaving: a collection that frees a live fragment, or hands one
# thread another's buffer, changes stdout.
#
# The matrix is worker count crossed with the budget policies, because those
# are what move WHEN a collection lands relative to a half-built page, which
# is the state the bugs were in. SPINEL_WORKERS=1 is included deliberately:
# it is the cooperative model, and a green thread parked at a yield with the
# collector running on the same worker is a different root set from a green
# thread parked while another worker collects.
#
# Two shape assertions keep the leg discriminating rather than merely green.
# A benchmark that stops collecting, or whose live graph shrinks to nothing,
# still produces the right digests -- and would defend nothing.
THREADED_RENDER_SRC := benchmark/bm_threaded_render.rb

threaded-render-test: $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB) $(SPINEL_TIMEOUT)
	@tmp=$$(mktemp -d /tmp/spinel-thrender.XXXXXX); ok=1; \
	$(SPINEL) $(THREADED_RENDER_SRC) -o "$$tmp/r" >"$$tmp/cc.out" 2>&1; rc=$$?; \
	[ $$rc -eq 0 ] || \
	  { echo "threaded-render-test: FAIL (compile, exit $$rc)"; tail -5 "$$tmp/cc.out"; rm -rf "$$tmp"; exit 1; }; \
	for w in 1 2 8; do \
	  for mode in default obj walk; do \
	    if [ "$$mode" = default ]; then unset SPINEL_GC_OBJ_BUDGET; \
	    else SPINEL_GC_OBJ_BUDGET=$$mode; export SPINEL_GC_OBJ_BUDGET; fi; \
	    SPINEL_WORKERS=$$w $(TIMEOUT60) "$$tmp/r" > "$$tmp/out.$$w.$$mode" 2>/dev/null || \
	      { echo "threaded-render-test: FAIL (W=$$w $$mode: exited non-zero)"; ok=0; continue; }; \
	    cmp -s "$$tmp/out.$$w.$$mode" $(THREADED_RENDER_SRC).expected || \
	      { echo "threaded-render-test: FAIL (W=$$w $$mode changed the answer)"; \
	        diff -u $(THREADED_RENDER_SRC).expected "$$tmp/out.$$w.$$mode" | head -6; ok=0; }; \
	  done; \
	  unset SPINEL_GC_OBJ_BUDGET; \
	done; \
	SPINEL_WORKERS=8 SPINEL_GC_MINOR=0 $(TIMEOUT60) "$$tmp/r" > "$$tmp/out.minor" 2>/dev/null; \
	cmp -s "$$tmp/out.minor" $(THREADED_RENDER_SRC).expected || \
	  { echo "threaded-render-test: FAIL (SPINEL_GC_MINOR=0 changed the answer)"; ok=0; }; \
	SPINEL_WORKERS=8 SPINEL_GC_PHASES=1 $(TIMEOUT60) "$$tmp/r" >/dev/null 2> "$$tmp/ph.err"; \
	colls=$$(sed -n 's/^\[gc\] \([0-9]*\) collections.*/\1/p' "$$tmp/ph.err" | tail -1); \
	marked=$$(sed -n 's/^\[gcph\] marked \([0-9]*\) objs.*/\1/p' "$$tmp/ph.err" | tail -1); \
	[ -n "$$colls" ] && [ -n "$$marked" ] || \
	  { echo "threaded-render-test: FAIL (no [gc]/[gcph] line under SPINEL_GC_PHASES)"; ok=0; colls=0; marked=0; }; \
	[ "$$colls" -ge 8 ] || \
	  { echo "threaded-render-test: FAIL (only $$colls collections: the workload stopped exercising the collector)"; ok=0; }; \
	awk -v m="$$marked" -v c="$$colls" 'BEGIN{exit !(c > 0 && m / c > 1000)}' || \
	  { echo "threaded-render-test: FAIL (mark walks $$marked objs over $$colls collections: the live graph is gone)"; ok=0; }; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "threaded-render-test: pass"; else exit 1; fi

GC_MINOR_TESTS := $(shell grep -l '^\# spinel: gc-minor$$' test/*.rb test/share/*.rb)

# Each program runs with the minor mark off and on and must answer the same;
# then once more under the generational verifier with stress on (every
# allocation collects, so every survivor promotes), which reports any holder
# the write barrier did not record -- the failure the two answers alone can
# only expose by luck.
GC_MINOR_RESULTS := $(patsubst test/%.rb,build/gc-minor-results/%.res,$(GC_MINOR_TESTS)) \
                    build/gc-minor-results/byref_param_store.chk \
                    build/gc-minor-results/byref_param_cond_store.chk \
                    build/gc-minor-results/never_young_store.chk \
                    build/gc-minor-results/store_value_after_collect.chk
gc-minor-test: $(GC_MINOR_RESULTS)
	@ok=1; for r in $(GC_MINOR_RESULTS); do [ "$$(cat $$r)" = 1 ] || ok=0; done; \
	if [ $$ok -eq 1 ]; then echo "gc-minor-test: pass"; else exit 1; fi
# One program per job, in its own temp dir; its FAIL lines print in one piece
# when it is done and its result file records 1 (pass) or 0.
# The sharing fixtures must exercise their handle and snapshot roots here too.
build/gc-minor-results/%.res: test/%.rb FORCE | $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB) $(SPINEL_TIMEOUT)
	@mkdir -p $(@D); tmp=$$(mktemp -d /tmp/spinel-gcminor.XXXXXX); ok=1; src=$<; \
	{ \
	  bn=$$(basename "$$src" .rb); \
	  $(SPINEL) "$$src" -o "$$tmp/$$bn" >"$$tmp/cc.out" 2>&1; rc=$$?; \
	  if [ $$rc -ne 0 ]; then \
	    echo "gc-minor-test: FAIL ($$bn: compile, exit $$rc)"; tail -5 "$$tmp/cc.out"; ok=0; \
	  else \
	  for mode in 0 1; do \
	    SPINEL_GC_MINOR=$$mode $(TIMEOUT60) "$$tmp/$$bn" > "$$tmp/$$bn.$$mode" 2>&1; \
	    rc=$$?; \
	    if [ $$rc -ne 0 ]; then echo "gc-minor-test: FAIL ($$bn: SPINEL_GC_MINOR=$$mode exited $$rc)"; tail -3 "$$tmp/$$bn.$$mode"; ok=0; \
	    elif ! cmp -s "$$tmp/$$bn.$$mode" "$$src.expected"; then \
	      echo "gc-minor-test: FAIL ($$bn: SPINEL_GC_MINOR=$$mode output mismatch)"; \
	      diff -u "$$src.expected" "$$tmp/$$bn.$$mode" | head -10; ok=0; fi; \
	  done; \
	  SPINEL_GC_MINOR=1 SPINEL_GC_VERIFY_GEN=1 SPINEL_GC_STRESS=1 $(TIMEOUT60) "$$tmp/$$bn" > "$$tmp/$$bn.stress" 2> "$$tmp/$$bn.verify"; \
	  rc=$$?; \
	  if [ $$rc -ne 0 ]; then \
	    echo "gc-minor-test: FAIL ($$bn: SPINEL_GC_STRESS exited $$rc)"; \
	    tail -3 "$$tmp/$$bn.verify"; ok=0; fi; \
	  if grep -q "generational check" "$$tmp/$$bn.verify"; then \
	    echo "gc-minor-test: FAIL ($$bn: a holder the barrier did not record)"; \
	    head -4 "$$tmp/$$bn.verify"; ok=0; fi; \
	  if ! cmp -s "$$tmp/$$bn.stress" "$$src.expected"; then \
	    echo "gc-minor-test: FAIL ($$bn: output differs under SPINEL_GC_STRESS)"; \
	    diff -u "$$src.expected" "$$tmp/$$bn.stress" | head -10; ok=0; fi; \
	  fi; \
	} > "$$tmp/log" 2>&1; \
	cat "$$tmp/log"; rm -rf "$$tmp"; echo $$ok > $@
# A store whose value collects and promotes its holder (#9277): under the
# generational verifier with minors from the allocation threshold, which is
# the order that loses the record (stress collects at every allocation and
# does not), no holder may go unrecorded.
build/gc-minor-results/store_value_after_collect.chk: FORCE | $(SPINEL) $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@mkdir -p $(@D); tmp=$$(mktemp -d /tmp/spinel-gcminor.XXXXXX); ok=1; \
	$(SPINEL) test/gc_minor_store_value_after_collect.rb -o "$$tmp/sv" >/dev/null 2>&1 || { echo "gc-minor-test: FAIL (store_value_after_collect: compile)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  SPINEL_GC_VERIFY_GEN=1 SPINEL_GC_THRESHOLD_KB=64 $(TIMEOUT60) "$$tmp/sv" > "$$tmp/out" 2>&1; \
	  if grep -q 'generational check' "$$tmp/out"; then \
	    echo "gc-minor-test: FAIL (a store whose value collects left its promoted holder unrecorded: #9277)"; grep 'generational check' "$$tmp/out" | head -2; ok=0; fi; \
	fi; \
	rm -rf "$$tmp"; echo $$ok > $@
build/gc-minor-results/byref_param_store.chk: FORCE | $(SPINEL) $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@mkdir -p $(@D); tmp=$$(mktemp -d /tmp/spinel-gcminor.XXXXXX); ok=1; \
	$(SPINEL) test/gc_minor_byref_param_same_name_cell.rb --no-line-map -c -o "$$tmp/bp.c" >/dev/null 2>&1; \
	sed -E -n '/^[^ ].* sp_emit\((const char \* \*_cell_io|sp_String \* lv_io)\) \{$$/,/^}$$/p' "$$tmp/bp.c" > "$$tmp/bp.emit"; \
	if [ ! -s "$$tmp/bp.emit" ] || grep -q sp_gc_wb "$$tmp/bp.emit"; then \
	  echo "gc-minor-test: FAIL (a by-reference parameter's store took a cell barrier: it reads a header off the caller's stack)"; ok=0; fi; \
	rm -rf "$$tmp"; echo $$ok > $@
# The same, past a condition whose C breaks over lines, one starting at
# column 0 and ending with `{` (#9197): the function runs to the next
# `static` line, not to the first `}` at column 0.
build/gc-minor-results/byref_param_cond_store.chk: FORCE | $(SPINEL) $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@mkdir -p $(@D); tmp=$$(mktemp -d /tmp/spinel-gcminor.XXXXXX); ok=1; \
	$(SPINEL) test/gc_minor_byref_param_cond_store.rb --no-line-map -c -o "$$tmp/bc.c" >/dev/null 2>&1; \
	awk '/^[^ ].* sp_layout_into\((const char \* \*_cell_io|sp_String \* lv_io), .*\) \{$$/ { f = 1; print; next } f && /^static / { exit } f' "$$tmp/bc.c" > "$$tmp/bc.into"; \
	if [ ! -s "$$tmp/bc.into" ] || ! grep -qE '_cell_io|lv_io' "$$tmp/bc.into" || grep -q sp_gc_wb "$$tmp/bc.into"; then \
	  echo "gc-minor-test: FAIL (a by-reference parameter's store after a multi-line condition took a cell barrier on the caller's stack)"; ok=0; fi; \
	rm -rf "$$tmp"; echo $$ok > $@
# (a literal's String is its handle, a static object that is never swept
# and holds nothing collectable, so its store takes no barrier either)
build/gc-minor-results/never_young_store.chk: FORCE | $(SPINEL) $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@mkdir -p $(@D); tmp=$$(mktemp -d /tmp/spinel-gcminor.XXXXXX); ok=1; \
	$(SPINEL) test/gc_minor_never_young_store.rb --no-line-map -c -o "$$tmp/ny.c" >/dev/null 2>&1; \
	sed -n '/^[^ ].* sp_Node_initialize(.*) {$$/,/^}$$/p' "$$tmp/ny.c" > "$$tmp/ny.init"; \
	sed -n '/^[^ ].* sp_grow(.*) {$$/,/^}$$/p' "$$tmp/ny.c" > "$$tmp/ny.grow"; \
	if [ ! -s "$$tmp/ny.init" ] || grep -E '= NULL;' "$$tmp/ny.init" | grep -q 'sp_gc_wb\|SP_WBO'; then \
	  echo "gc-minor-test: FAIL (a store of nil took a barrier: nil is no object)"; ok=0; fi; \
	if ! grep -q '_o\.s);' "$$tmp/ny.init" || grep '_o\.s);' "$$tmp/ny.init" | grep -q 'sp_gc_wb\|SP_WBO'; then \
	  echo "gc-minor-test: FAIL (a store of a literal's handle took a barrier: it is a static object)"; ok=0; fi; \
	if [ "$$(grep -c sp_gc_wb "$$tmp/ny.grow")" != 3 ]; then \
	  echo "gc-minor-test: FAIL (a store of a fresh object or string lost its barrier)"; ok=0; fi; \
	rm -rf "$$tmp"; echo $$ok > $@

# ---- Rescued-exception backtrace (#4310) ----
# The frame substrate is a DEBUG build's: sp_bt_enabled is set by a --debug
# main(), and a release build has no symbols to format, so the suite (which
# builds release) can only assert that #backtrace answers an array. This builds
# the fixture the way a debugging user does and checks the chain is really
# there, innermost frame first, with the raising method named.
# int-min-test: a local that no nil can reach holds -2**63 as that number in
# every overflow mode, not as the nil sentinel (#7612). Run in wrap too, the mode
# a bitboard program uses.
int-min-test: $(SPINEL) $(SP_RT_LIB)
	@tmp=$$(mktemp -d /tmp/spinel-intmin.XXXXXX); ok=1; \
	for m in raise wrap; do \
	  $(SPINEL) --int-overflow=$$m test/int_min_plain_locals.rb -o "$$tmp/im" >"$$tmp/im.err" 2>&1 || \
	    { echo "int-min-test: FAIL (compile, $$m)"; sed -n 1,3p "$$tmp/im.err"; ok=0; continue; }; \
	  "$$tmp/im" 2>&1 | cmp -s - test/int_min_plain_locals.rb.expected || \
	    { echo "int-min-test: FAIL ($$m: -2**63 read as nil)"; ok=0; }; \
	done; rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "int-min-test: pass"; else exit 1; fi

backtrace-test: $(SPINEL) $(SP_RT_LIB)
	@tmp=$$(mktemp -d /tmp/spinel-bt.XXXXXX); ok=1; \
	$(SPINEL) --debug --no-inline-hot test/backtrace/rescued_chain.rb -o "$$tmp/bt" >/dev/null 2>&1 || \
	  { echo "backtrace-test: FAIL (compile)"; rm -rf "$$tmp"; exit 1; }; \
	"$$tmp/bt" > "$$tmp/out" 2>&1; \
	grep -q "ArgumentError: bad -1" "$$tmp/out" || { echo "backtrace-test: FAIL (the rescue did not run)"; ok=0; }; \
	for f in "Feeder#inner" "Feeder#feed" "Driver#run"; do \
	  grep -q "$$f" "$$tmp/out" || { echo "backtrace-test: FAIL (#4310: frame $$f missing from a rescued backtrace)"; ok=0; }; \
	done; \
	[ "$$(grep -c "rescued_chain.rb" "$$tmp/out")" -ge 4 ] || \
	  { echo "backtrace-test: FAIL (#4310: fewer than 4 frames)"; cat "$$tmp/out"; ok=0; }; \
	head -2 "$$tmp/out" | tail -1 | grep -q "Feeder#inner" || \
	  { echo "backtrace-test: FAIL (#4310: the raising frame is not first)"; cat "$$tmp/out"; ok=0; }; \
	if [ "$$(uname)" = Darwin ]; then \
	  SPINEL_BT_WALK=1 "$$tmp/bt" > "$$tmp/walk.out" 2>&1; \
	  cmp -s "$$tmp/out" "$$tmp/walk.out" || \
	    { echo "backtrace-test: FAIL (#9930: the frame-pointer walk answers other frames)"; cat "$$tmp/walk.out"; ok=0; }; \
	fi; \
	$(SPINEL) --debug --no-inline-hot test/backtrace/pass_through_rescue.rb -o "$$tmp/pt" >/dev/null 2>&1 || \
	  { echo "backtrace-test: FAIL (compile pass_through_rescue)"; ok=0; }; \
	"$$tmp/pt" > "$$tmp/pt.out" 2>&1; \
	for f in "Chain#inner" "Chain#mid" "Chain#outer" "Chain#top"; do \
	  grep -q "$$f" "$$tmp/pt.out" || { echo "backtrace-test: FAIL (#5084: frame $$f cut by a rescue that did not match)"; cat "$$tmp/pt.out"; ok=0; }; \
	done; \
	$(SPINEL) --debug --no-inline-hot test/backtrace/ensure_frames.rb -o "$$tmp/ef" >/dev/null 2>&1 || \
	  { echo "backtrace-test: FAIL (compile ensure_frames)"; ok=0; }; \
	"$$tmp/ef" > "$$tmp/ef.out" 2>&1; \
	cmp -s "$$tmp/ef.out" test/backtrace/ensure_frames.rb.expected || \
	  { echo "backtrace-test: FAIL (ensure lost or replaced the original frames)"; cat "$$tmp/ef.out"; ok=0; }; \
	$(SPINEL) --debug --no-inline-hot test/backtrace/ensure_uncaught.rb -o "$$tmp/eu" >/dev/null 2>&1 || \
	  { echo "backtrace-test: FAIL (compile ensure_uncaught)"; ok=0; }; \
	"$$tmp/eu" > "$$tmp/eu.out" 2>&1; status=$$?; \
	[ "$$status" -eq 1 ] && head -1 "$$tmp/eu.out" | grep -q "ensure_uncaught.rb:\([0-9]*:\)\{0,1\}in .boom': boom (RuntimeError)" || \
	  { echo "backtrace-test: FAIL (uncaught exception lost the raising frame)"; cat "$$tmp/eu.out"; ok=0; }; \
	"$$tmp/eu" reraise > "$$tmp/er.out" 2>&1; status=$$?; \
	[ "$$status" -eq 1 ] && head -1 "$$tmp/er.out" | grep -q "ensure_uncaught.rb:\([0-9]*:\)\{0,1\}in .boom': boom (RuntimeError)" || \
	  { echo "backtrace-test: FAIL (bare raise inside ensure lost the raising frame)"; cat "$$tmp/er.out"; ok=0; }; \
	$(SPINEL) --debug --no-inline-hot test/backtrace/required_main.rb -o "$$tmp/rq" >/dev/null 2>&1 || \
	  { echo "backtrace-test: FAIL (compile required_main)"; ok=0; }; \
	"$$tmp/rq" > "$$tmp/rq.out" 2>&1; \
	l3=; l17=; case "$$(uname -s)" in Linux|Darwin) l3=3:; l17=17:;; esac; \
	for f in "required_lib.rb:$${l3}in .Lib#inner'" "required_lib.rb:\([0-9]*:\)\{0,1\}in .Lib#boom'" "required_lib.rb:\([0-9]*:\)\{0,1\}in .Lib.go'" "required_main.rb:\([0-9]*:\)\{0,1\}in .Top#run'" "required_lib.rb:$${l17}in .lib_inner'" "required_lib.rb:\([0-9]*:\)\{0,1\}in .lib_outer'" "required_main.rb:\([0-9]*:\)\{0,1\}in .entry_run'"; do \
	  grep -q "$$f" "$$tmp/rq.out" || { echo "backtrace-test: FAIL (#7658: no frame $$f)"; cat "$$tmp/rq.out"; ok=0; }; \
	done; \
	grep -q "required_main.rb:\([0-9]*:\)\{0,1\}in .\(Lib\|lib_\)" "$$tmp/rq.out" && { echo "backtrace-test: FAIL (#7658: a Lib frame names the entry script)"; cat "$$tmp/rq.out"; ok=0; }; \
	case "$$(uname -s)" in Linux|Darwin) \
	  $(SPINEL) --debug --no-inline-hot test/backtrace/block_frames.rb -o "$$tmp/bf" >/dev/null 2>&1 || \
	    { echo "backtrace-test: FAIL (compile block_frames)"; ok=0; }; \
	  "$$tmp/bf" > "$$tmp/bf.out" 2>&1; \
	  for f in "block_frames.rb:14:in .block in Runner#run'" "block_frames.rb:16:in .block (2 levels) in Runner#run'" \
	           "block_frames.rb:20:in .block (3 levels) in Runner#run'" "block_frames.rb:29:in .block in <main>'" \
	           "block_frames.rb:31:in .block in <main>'" "block_frames_lib.rb:2:in .block in lib_blocks'"; do \
	    grep -q "$$f" "$$tmp/bf.out" || { echo "backtrace-test: FAIL (a frame inside a block: no $$f)"; cat "$$tmp/bf.out"; ok=0; }; \
	  done; \
	  $(SPINEL) --debug --no-inline-hot test/backtrace/joint_guard_line.rb -o "$$tmp/jg" >/dev/null 2>&1 || \
	    { echo "backtrace-test: FAIL (compile joint_guard_line)"; ok=0; }; \
	  "$$tmp/jg" > "$$tmp/jg.out" 2>&1; \
	  grep -q "joint_guard_line.rb:8:in .upd'" "$$tmp/jg.out" || \
	    { echo "backtrace-test: FAIL (a joint guard's first index raised under another statement's line)"; cat "$$tmp/jg.out"; ok=0; };; \
	esac; \
	$(SPINEL) -g test/backtrace/cold_split.rb -o "$$tmp/cs" >/dev/null 2>&1 || \
	  { echo "backtrace-test: FAIL (compile cold_split)"; ok=0; }; \
	"$$tmp/cs" > "$$tmp/cs.out" 2>&1; \
	grep -q "in .Spike[.]inner'" "$$tmp/cs.out" || \
	  { echo "backtrace-test: FAIL (-g: no Spike.inner frame)"; cat "$$tmp/cs.out"; ok=0; }; \
	[ -z "$$(uniq -d "$$tmp/cs.out")" ] || \
	  { echo "backtrace-test: FAIL (-g: one frame named twice in a row, again for its cold piece)"; cat "$$tmp/cs.out"; ok=0; }; \
	grep -q "in .[^']*[.]\(cold\|part\|isra\|constprop\)" "$$tmp/cs.out" && \
	  { echo "backtrace-test: FAIL (-g: a frame keeps the C compiler's clone suffix)"; cat "$$tmp/cs.out"; ok=0; }; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "backtrace-test: pass"; else exit 1; fi

# ---- RBS extractor golden tests ----
RBS_TEST_SRCS := $(sort $(wildcard test/rbs/*.rbs))

ifeq ($(wildcard $(RBS_INC)/rbs/parser.h),)
rbs-test:
	@echo "rbs-test: skipped (vendor/rbs not fetched; run 'make deps')"
regen-rbs-expected:
	@echo "regen-rbs-expected: skipped (vendor/rbs not fetched; run 'make deps')"
else
rbs-test: $(RBS_EXTRACT_BIN)
	@fail=0; n=0; \
	for f in $(RBS_TEST_SRCS); do \
	  n=$$((n+1)); \
	  exp="$${f%.rbs}.seed.expected"; \
	  if [ ! -f "$$exp" ]; then echo "rbs-test: MISSING golden $$exp"; fail=1; continue; fi; \
	  d=$$($(RBS_EXTRACT_BIN) "$$f" 2>/dev/null | diff -u "$$exp" - 2>&1); \
	  if [ -z "$$d" ]; then \
	    if [ -t 1 ]; then printf .; fi; \
	  else \
	    echo; echo "rbs-test FAIL: $$f"; echo "$$d"; fail=1; \
	  fi; \
	done; \
	if [ -t 1 ]; then printf '\n'; fi; \
	tmp=$$(mktemp -d /tmp/spinel-rbscyc.XXXXXX); \
	awk '{printf "%s\r\n", $$0}' test/rbs/positions.rbs > "$$tmp/positions.rbs"; \
	for f in test/rbs/positions.rbs "$$tmp/positions.rbs"; do \
	  if ! $(RBS_EXTRACT_BIN) --positions "$$f" > "$$tmp/positions.seed" 2>"$$tmp/positions.err"; then \
	    echo "rbs-test FAIL: position fixture $$f did not extract"; fail=1; continue; fi; \
	  if [ -s "$$tmp/positions.err" ]; then echo "rbs-test FAIL: position fixture $$f produced diagnostics"; fail=1; fi; \
	  d=$$(awk -v src="src $$f:" 'index($$0, src) == 1 { $$0 = "src positions.rbs:" substr($$0, length(src) + 1) } { print }' "$$tmp/positions.seed" \
	    | diff -u test/rbs/positions.positions.expected -); \
	  if [ -n "$$d" ]; then echo "rbs-test FAIL: position records for $$f"; echo "$$d"; fail=1; fi; \
	done; \
	mkdir -p "$$tmp/d"; ln -s . "$$tmp/d/d"; \
	mkdir -p "$$tmp/b/inner"; ln -s .. "$$tmp/b/inner/up"; \
	mkdir -p "$$tmp/x" "$$tmp/y"; ln -s ../y "$$tmp/x/toy"; ln -s ../x "$$tmp/y/tox"; \
	printf 'class Cyc\n  def a: () -> String\nend\n' > "$$tmp/d/t.rbs"; \
	for t in d b x; do \
	  if [ -n "$$($(RBS_EXTRACT_BIN) "$$tmp/$$t" 2>&1 >/dev/null)" ]; then \
	    echo "rbs-test FAIL: a directory cycle under $$t was walked (#4159)"; fail=1; fi; \
	done; \
	$(RBS_EXTRACT_BIN) "$$tmp/d" 2>/dev/null | grep -q '^class Cyc$$' || \
	  { echo "rbs-test FAIL: an .rbs beside a cycle was not read (#4159)"; fail=1; }; \
	if $(RBS_EXTRACT_BIN) "$$tmp/nosuch" 2>&1 >/dev/null | grep -q 'not found'; then \
	  echo "rbs-test FAIL: stat failure still reported as 'not found' (#4159)"; fail=1; fi; \
	rm -rf "$$tmp"; \
	if [ $$fail -ne 0 ]; then echo "RBS extractor tests: FAIL"; exit 1; fi; \
	echo "RBS extractor tests: $$n pass"

regen-rbs-expected: $(RBS_EXTRACT_BIN)
	@for f in $(RBS_TEST_SRCS); do \
	  $(RBS_EXTRACT_BIN) "$$f" > "$${f%.rbs}.seed.expected"; \
	  echo "regen: $${f%.rbs}.seed.expected"; \
	done
endif

# End-to-end --rbs seeding check (#1417). The extractor emits a module-nested
# class under its qualified name (`Outer_Box`), but the compiler's class table
# stores the leaf name (`Box`) + enclosing_class. seed_class_index must match
# the two so the seed reaches the class. The fixture's `@label` is declared
# `String?` but only ever assigned nil, so inference alone leaves it poly --
# only an applied seed pins it to a `const char *` field. The extractor must sit
# beside $(SPINEL) (main.c looks for it as a sibling), so copy it there first.
ifeq ($(wildcard $(RBS_INC)/rbs/parser.h),)
rbs-seed-test:
	@echo "rbs-seed-test: skipped (vendor/rbs not fetched; run 'make deps')"
else
# A program whose check is its output needs no arm here:
# share-strings-test runs every test/rbs-seed program that has an .expected
# with its signatures, plain and under GC stress 1. An arm is for a check
# that output cannot express (a refusal, a diagnostic, the C).
# contradicted_returns checks a group of refusal fixtures, not one program.
RBS_SEED_CHECKS := $(patsubst test/rbs-seed/%.rb,%,$(shell grep -l '^\# spinel: rbs-seed-check$$' test/rbs-seed/*.rb)) contradicted_returns
RBS_SEED_RUN_CHECKS := $(patsubst test/rbs-seed/%.rb,%,$(shell grep -l '^\# spinel: rbs-seed-run$$' test/rbs-seed/*.rb))
RBS_SEED_RESULTS := $(patsubst %,build/rbs-seed-results/%.res,$(RBS_SEED_CHECKS)) \
                    $(patsubst %,build/rbs-seed-results/%.run,$(RBS_SEED_RUN_CHECKS))
# Applying a directory of signatures finds each method and each earlier
# declaration through an index; one of rbs-seed-test's legs.
.PHONY: rbs-seed-scale-test
rbs-seed-scale-test: rbs-seed-extractor
	@SPINEL="$(SPINEL)" sh tools/rbs_seed_scale_test.sh
rbs-seed-test: rbs-seed-scale-test $(RBS_SEED_RESULTS)
	@ok=1; for r in $(RBS_SEED_RESULTS); do [ "$$(cat $$r)" = 1 ] || ok=0; done; \
	if [ $$ok -eq 1 ]; then echo "rbs-seed-test: pass"; else exit 1; fi
# The extractor must sit beside $(SPINEL) before any check compiles.
rbs-seed-extractor: $(SPINEL) $(RBS_EXTRACT_BIN)
	@cp -f $(RBS_EXTRACT_BIN) $(dir $(SPINEL))spinel_rbs_extract
# One check per job: each runs in its own temp dir, prints its FAIL lines
# in one piece when done, and records 1 (pass) or 0 in its result file.
build/rbs-seed-results/%.res: FORCE | rbs-seed-extractor $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@mkdir -p $(@D); tmp=$$(mktemp -d /tmp/spinel-rbsseed.XXXXXX); ok=1; \
	{ case $* in \
	renarrow_reset_return_only) \
	calls=$$($(SPINEL) test/rbs-seed/renarrow_reset_return_only.rb --rbs test/rbs-seed/sig --timing -c --no-line-map -o "$$tmp/rro.c" 2>&1 | sed -n 's/^spinel-timing: pass=infer_param_types ms=[0-9.]* calls=\([0-9]*\).*/\1/p'); \
	case "$$calls" in ''|*[!0-9]*) echo "rbs-seed-test: FAIL (no infer_param_types call count for renarrow_reset_return_only)"; ok=0;; \
	  *) [ "$$calls" -lt 32 ] || { echo "rbs-seed-test: FAIL (the re-narrow loop ran $$calls binds: with only a return reset, its re-derivation kept the no-change exit from firing)"; ok=0; };; \
	esac; \
	;; \
	time_unknown_method_seeded_return) \
	$(SPINEL) test/rbs-seed/time_unknown_method_seeded_return.rb --rbs test/rbs-seed/sig --defer-refusals -o "$$tmp/tums" >"$$tmp/tums.err" 2>&1 && \
	  "$$tmp/tums" > "$$tmp/tums.out" 2>/dev/null && cmp -s "$$tmp/tums.out" test/rbs-seed/time_unknown_method_seeded_return.expected || { echo "rbs-seed-test: FAIL (a Time method nothing defines contradicted a seeded return)"; sed -n 1,3p "$$tmp/tums.err"; ok=0; }; \
	;; \
	promote_int_table_seed) \
	$(SPINEL) test/rbs-seed/promote_int_table_seed.rb --rbs test/rbs-seed/sig --int-overflow=promote -o "$$tmp/pits" >"$$tmp/pits.err" 2>&1 && \
	  "$$tmp/pits" > "$$tmp/pits.out" 2>/dev/null && cmp -s "$$tmp/pits.out" test/rbs-seed/promote_int_table_seed.expected || { echo "rbs-seed-test: FAIL (an Array[Array[Integer]] ivar seed under --int-overflow=promote, its rows holding boxed Integers)"; sed -n 1,3p "$$tmp/pits.err"; ok=0; }; \
	;; \
	attr_writer_poly_value) \
	$(SPINEL) test/rbs-seed/attr_writer_poly_value.rb --rbs test/rbs-seed/sig -o "$$tmp/awp" >/dev/null 2>&1 && \
	  "$$tmp/awp" > "$$tmp/awp.out" 2>/dev/null && cmp -s "$$tmp/awp.out" test/rbs-seed/attr_writer_poly_value.expected || { echo "rbs-seed-test: FAIL (#4856 a boxed value into an --rbs Integer attr as a method's value)"; ok=0; }; \
	;; \
	seed_param_through_untyped) \
	if $(SPINEL) test/rbs-seed/seed_param_through_untyped.rb --rbs test/rbs-seed/sig -o "$$tmp/sptu" >/dev/null 2>"$$tmp/sptu.err"; then \
	  echo "rbs-seed-test: FAIL (#10681 a String through untyped parameters into an Array[String] one compiled)"; ok=0; \
	else \
	  grep -q 'parameter value of as_array is declared Array\[String\] but this call passes String' "$$tmp/sptu.err" && \
	  grep -q 'The value is parameter value of wrap, which every call of wrap hands a String' "$$tmp/sptu.err" || \
	  { echo "rbs-seed-test: FAIL (#10681 the refusal of a String through untyped parameters)"; sed -n 1,4p "$$tmp/sptu.err"; ok=0; }; \
	fi; \
	;; \
	widen_aliased_container_refuse) \
	if $(SPINEL) test/rbs-seed/widen_aliased_container_refuse.rb --rbs test/rbs-seed/sig -o "$$tmp/wacr" >/dev/null 2>"$$tmp/wacr.err"; then \
	  echo "rbs-seed-test: FAIL (aliased container widening compiled instead of refusing)"; ok=0; \
	else \
	  SP_COLLECT_ERRORS=1 $(SPINEL) test/rbs-seed/widen_aliased_container_refuse.rb --rbs test/rbs-seed/sig -c -o "$$tmp/wacr.c" >/dev/null 2>"$$tmp/wacr.all"; \
	  [ "$$(grep -c 'a parameter default given a Array, which no conversion keeps in its sp_PolyArray \* slot' "$$tmp/wacr.all")" = 2 ] && \
	  [ "$$(grep -c 'a parameter default given a Hash, which no conversion keeps in its sp_StrPolyHash \* slot' "$$tmp/wacr.all")" = 3 ] && \
	  grep -q 'an instance variable write given a Hash, which no conversion keeps in its sp_StrPolyHash \* slot' "$$tmp/wacr.all" || \
	  { echo "rbs-seed-test: FAIL (expected all 6 aliased/recursive container widening refusals)"; cat "$$tmp/wacr.all"; ok=0; }; \
	fi; \
	;; \
	dyn_send_arm_seed_contradiction) \
	$(SPINEL) test/rbs-seed/dyn_send_arm_seed_contradiction.rb --rbs test/rbs-seed/sig -o "$$tmp/dasc" >/dev/null 2>&1 && \
	  "$$tmp/dasc" > "$$tmp/dasc.out" 2>/dev/null && cmp -s "$$tmp/dasc.out" test/rbs-seed/dyn_send_arm_seed_contradiction.expected || { echo "rbs-seed-test: FAIL (#6672 a runtime-name send arm contradicting a seeded parameter: refused, or did not raise TypeError when chosen)"; ok=0; }; \
	;; \
	sym_hash_seed_boxed_values) \
	$(SPINEL) test/rbs-seed/sym_hash_seed_boxed_values.rb --rbs test/rbs-seed/sig --emit-types -o "$$tmp/shsb.json" >/dev/null 2>&1 || { echo "rbs-seed-test: FAIL (--emit-types on sym_hash_seed_boxed_values)"; ok=0; }; \
	grep -E -q '"line":10,"col":4,[^}]*"sym_poly_hash"' "$$tmp/shsb.json" || { echo "rbs-seed-test: FAIL (a Hash[Symbol, Integer] ivar seed did not reach the analyzer: the slot is not sym_poly_hash)"; ok=0; }; \
	grep -E -q '"line":22,"col":12,[^}]*"sym_poly_hash"' "$$tmp/shsb.json" || { echo "rbs-seed-test: FAIL (a Hash[Symbol, Integer] parameter seed did not reach the analyzer)"; ok=0; }; \
	grep -E -q '"line":28,"col":12,[^}]*"sym_poly_hash"' "$$tmp/shsb.json" || { echo "rbs-seed-test: FAIL (a Hash[Symbol, String] parameter seed did not reach the analyzer)"; ok=0; }; \
	;; \
	seed_ret_instance_for_class) \
	$(SPINEL) test/rbs-seed/seed_ret_instance_for_class.rb --rbs test/rbs-seed/sig -o "$$tmp/sric" >/dev/null 2>"$$tmp/sric.err" && \
	  "$$tmp/sric" > "$$tmp/sric.out" 2>/dev/null && cmp -s "$$tmp/sric.out" test/rbs-seed/seed_ret_instance_for_class.expected || { echo "rbs-seed-test: FAIL (an instance return seed on a method returning the class itself)"; ok=0; }; \
	[ "$$(grep -c 'returns the class itself' "$$tmp/sric.err")" = 2 ] || { echo "rbs-seed-test: FAIL (an instance return seed contradicting a class-valued body was not reported)"; ok=0; }; \
	;; \
	seed_ret_singleton_union) \
	$(SPINEL) test/rbs-seed/seed_ret_singleton_union.rb --rbs test/rbs-seed/sig -o "$$tmp/srsu" >/dev/null 2>"$$tmp/srsu.err" && \
	  "$$tmp/srsu" > "$$tmp/srsu.out" 2>/dev/null && cmp -s "$$tmp/srsu.out" test/rbs-seed/seed_ret_singleton_union.expected || { echo "rbs-seed-test: FAIL (a singleton(...) return seed)"; ok=0; }; \
	if grep -q 'returns the class itself' "$$tmp/srsu.err"; then echo "rbs-seed-test: FAIL (a singleton(...) union return was reported as declaring an instance, #5036)"; ok=0; fi; \
	;; \
	hash_or_write_index_setter) \
	$(SPINEL) test/rbs-seed/hash_or_write_index_setter.rb --rbs test/rbs-seed/sig -o "$$tmp/hos" >/dev/null 2>&1 && \
	  "$$tmp/hos" > "$$tmp/hos.out" 2>/dev/null && cmp -s "$$tmp/hos.out" test/rbs-seed/hash_or_write_index_setter.expected || { echo "rbs-seed-test: FAIL (#4889 an index write into (@h ||= {}) bound a user []=)"; ok=0; }; \
	;; \
	poly_aset_strbuf_int_arm) \
	$(SPINEL) test/rbs-seed/poly_aset_strbuf_int_arm.rb --rbs test/rbs-seed/sig -o "$$tmp/pas" >/dev/null 2>&1 && \
	  "$$tmp/pas" > "$$tmp/pas.out" 2>/dev/null && cmp -s "$$tmp/pas.out" test/rbs-seed/poly_aset_strbuf_int_arm.expected || { echo "rbs-seed-test: FAIL (#4929 a poly []= handed a String to an Integer-seeded arm)"; ok=0; }; \
	;; \
	bare_call_override_unify) \
	$(SPINEL) test/rbs-seed/bare_call_override_unify.rb --rbs test/rbs-seed/sig -o "$$tmp/bco" >/dev/null 2>&1 && \
	  "$$tmp/bco" > "$$tmp/bco.out" 2>/dev/null && cmp -s "$$tmp/bco.out" test/rbs-seed/bare_call_override_unify.expected || { echo "rbs-seed-test: FAIL (#4600 bare call to an overridden method under a declared return)"; ok=0; }; \
	;; \
	declared_param_reassigned_poly) \
	$(SPINEL) test/rbs-seed/declared_param_reassigned_poly.rb --rbs test/rbs-seed/sig -o "$$tmp/dpr" >/dev/null 2>&1 && \
	  "$$tmp/dpr" > "$$tmp/dpr.out" 2>/dev/null && cmp -s "$$tmp/dpr.out" test/rbs-seed/declared_param_reassigned_poly.expected || { echo "rbs-seed-test: FAIL (#4640 a declared parameter reassigned from a poly value)"; ok=0; }; \
	;; \
	kw_nil_from_poly_hash) \
	$(SPINEL) test/rbs-seed/kw_nil_from_poly_hash.rb --rbs test/rbs-seed/sig -o "$$tmp/knp" >/dev/null 2>&1 && \
	  "$$tmp/knp" > "$$tmp/knp.out" 2>/dev/null && cmp -s "$$tmp/knp.out" test/rbs-seed/kw_nil_from_poly_hash.expected || { echo "rbs-seed-test: FAIL (#5967 a nil keyword read out of a boxed ** into an --rbs Integer? or Float? parameter)"; ok=0; }; \
	;; \
	inherited_class_keeps_narrowed_ivar) \
	$(SPINEL) test/rbs-seed/inherited_class_keeps_narrowed_ivar.rb --rbs test/rbs-seed/sig -o "$$tmp/ick" >/dev/null 2>&1 && \
	  "$$tmp/ick" > "$$tmp/ick.out" 2>/dev/null && cmp -s "$$tmp/ick.out" test/rbs-seed/inherited_class_keeps_narrowed_ivar.expected || { echo "rbs-seed-test: FAIL (#4642 a subclass's narrowed ivar loses its pin in the layout rebuild)"; ok=0; }; \
	;; \
	nested_ivar) \
	$(SPINEL) test/rbs-seed/nested_ivar.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/out.c" 2>/dev/null; \
	grep -Eq '$(STR_SLOT_RE)[[:space:]]*iv_label' "$$tmp/out.c" || { echo "rbs-seed-test: FAIL (#1417: module-nested-class seed not applied)"; ok=0; }; \
	if grep -Eq 'sp_RbVal[[:space:]]+iv_label' "$$tmp/out.c"; then echo "rbs-seed-test: FAIL (#1417: ivar stayed poly)"; ok=0; fi; \
	$(CC) -fsyntax-only -Ilib "$$tmp/out.c" 2>/dev/null || { echo "rbs-seed-test: FAIL (nested_ivar C invalid)"; ok=0; }; \
	;; \
	seed_unknown_class_warns) \
	$(SPINEL) test/rbs-seed/seed_unknown_class_warns.rb --rbs test/rbs-seed/sig -o "$$tmp/suc" 2>"$$tmp/suc.err" >/dev/null; \
	grep -q 'warning: --rbs: Lane::Probe @bus: Bus names no class of the program; the seed is ignored' "$$tmp/suc.err" || { echo "rbs-seed-test: FAIL (an ivar seed naming no class was dropped without a warning)"; ok=0; }; \
	grep -q 'warning: --rbs: Lane::Probe#poke: Bus names no class of the program; the seed is ignored' "$$tmp/suc.err" || { echo "rbs-seed-test: FAIL (a parameter seed naming no class was dropped without a warning)"; ok=0; }; \
	[ "$$(grep -c 'names no class' "$$tmp/suc.err")" = 2 ] || { echo "rbs-seed-test: FAIL (a seed naming a builtin or a known class warned)"; sed -n 1,4p "$$tmp/suc.err"; ok=0; }; \
	"$$tmp/suc" > "$$tmp/suc.out" 2>/dev/null && cmp -s "$$tmp/suc.out" test/rbs-seed/seed_unknown_class_warns.expected || { echo "rbs-seed-test: FAIL (seed_unknown_class_warns output mismatch)"; ok=0; }; \
	;; \
	nested_array_ivar) \
	$(SPINEL) test/rbs-seed/nested_array_ivar.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/nai.c" 2>"$$tmp/nai.err"; \
	grep -Eq 'sp_PtrArray[[:space:]]+\*[[:space:]]*iv_ints' "$$tmp/nai.c" || { echo "rbs-seed-test: FAIL (Array[Array[Integer]] seed did not reach the table)"; ok=0; }; \
	grep -Eq 'sp_PtrArray[[:space:]]+\*[[:space:]]*iv_flts' "$$tmp/nai.c" || { echo "rbs-seed-test: FAIL (Array[Array[Float]] seed did not reach the table)"; ok=0; }; \
	if grep -q 'warning: --rbs' "$$tmp/nai.err"; then echo "rbs-seed-test: FAIL (honoured nested seed still warned)"; sed -n 1,2p "$$tmp/nai.err"; ok=0; fi; \
	if $(SPINEL) test/rbs-seed/nested_array_ivar.rb --rbs test/rbs-seed/sig -o "$$tmp/nai" 2>/dev/null; then \
	  if "$$tmp/nai" > "$$tmp/nai.out" 2>/dev/null; then \
	    cmp -s "$$tmp/nai.out" test/rbs-seed/nested_array_ivar.expected || \
	      { echo "rbs-seed-test: FAIL (nested array seed output mismatch)"; diff -u test/rbs-seed/nested_array_ivar.expected "$$tmp/nai.out" || true; ok=0; }; \
	  else echo "rbs-seed-test: FAIL (nested array seed binary exited non-zero)"; ok=0; fi; \
	else echo "rbs-seed-test: FAIL (nested array seed binary did not build)"; ok=0; fi; \
	;; \
	nested_array_empty_rows) \
	$(SPINEL) test/rbs-seed/nested_array_empty_rows.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/ner.c" 2>"$$tmp/ner.err"; \
	for iv in iv_a iv_b iv_c iv_d; do grep -Eq "sp_PtrArray[[:space:]]+\*[[:space:]]*$$iv" "$$tmp/ner.c" || { echo "rbs-seed-test: FAIL (#4484: nested seed did not supply the row kind for $$iv)"; ok=0; }; done; \
	if grep -q 'warning: --rbs' "$$tmp/ner.err"; then echo "rbs-seed-test: FAIL (#4484: empty-row table still warned)"; sed -n 1,2p "$$tmp/ner.err"; ok=0; fi; \
	if $(SPINEL) test/rbs-seed/nested_array_empty_rows.rb --rbs test/rbs-seed/sig -o "$$tmp/ner" 2>/dev/null; then \
	  if "$$tmp/ner" > "$$tmp/ner.out" 2>/dev/null; then \
	    cmp -s "$$tmp/ner.out" test/rbs-seed/nested_array_empty_rows.expected || \
	      { echo "rbs-seed-test: FAIL (#4484: empty-row table output mismatch)"; diff -u test/rbs-seed/nested_array_empty_rows.expected "$$tmp/ner.out" || true; ok=0; }; \
	  else echo "rbs-seed-test: FAIL (#4484: empty-row table binary exited non-zero)"; ok=0; fi; \
	else echo "rbs-seed-test: FAIL (#4484: empty-row table binary did not build)"; ok=0; fi; \
	;; \
	nested_array_seed_conflict) \
	if $(SPINEL) test/rbs-seed/nested_array_seed_conflict.rb --rbs test/rbs-seed/sig -o "$$tmp/nsc" >"$$tmp/nsc.err" 2>&1; then \
	  echo "rbs-seed-test: FAIL (#4484: a nested seed against rows of the other kind was not refused)"; ok=0; \
	elif ! grep -q 'seed contradicted' "$$tmp/nsc.err"; then \
	  echo "rbs-seed-test: FAIL (#4484: nested seed conflict refused for another reason)"; sed -n 1,2p "$$tmp/nsc.err"; ok=0; fi; \
	;; \
	nested_array_literal_rows_conflict) \
	if $(SPINEL) test/rbs-seed/nested_array_literal_rows_conflict.rb --rbs test/rbs-seed/sig -o "$$tmp/nlrc" >"$$tmp/nlrc.err" 2>&1; then \
	  echo "rbs-seed-test: FAIL (the literal rows of a nested seed took a String and were not refused)"; ok=0; \
	elif ! grep -q 'an Array push given a String' "$$tmp/nlrc.err" || grep -q 'did not converge' "$$tmp/nlrc.err"; then \
	  echo "rbs-seed-test: FAIL (literal rows against a nested seed refused for another reason)"; sed -n 1,2p "$$tmp/nlrc.err"; ok=0; fi; \
	;; \
	boundary) \
	$(SPINEL) test/rbs-seed/boundary.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/b.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/b.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/b" 2>"$$tmp/b.err"; then \
	  "$$tmp/b" > "$$tmp/b.out" 2>/dev/null; \
	  cmp -s "$$tmp/b.out" test/rbs-seed/boundary.expected || { echo "rbs-seed-test: FAIL (#1417 boundary output mismatch)"; diff -u test/rbs-seed/boundary.expected "$$tmp/b.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (#1417 boundary coercion C did not compile)"; ok=0; fi; \
	;; \
	module_clone_divergent) \
	$(SPINEL) test/rbs-seed/module_clone_divergent.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/mc.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/mc.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/mc" 2>"$$tmp/mc.err"; then \
	  "$$tmp/mc" > "$$tmp/mc.out" 2>/dev/null; \
	  cmp -s "$$tmp/mc.out" test/rbs-seed/module_clone_divergent.expected || { echo "rbs-seed-test: FAIL (#2008 module-clone divergent-hash output mismatch)"; diff -u test/rbs-seed/module_clone_divergent.expected "$$tmp/mc.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (#2008 module-clone divergent-hash C did not compile)"; ok=0; fi; \
	;; \
	nilable_return) \
	$(SPINEL) test/rbs-seed/nilable_return.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/nr.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/nr.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/nr" 2>"$$tmp/nr.err"; then \
	  "$$tmp/nr" > "$$tmp/nr.out" 2>/dev/null; \
	  cmp -s "$$tmp/nr.out" test/rbs-seed/nilable_return.expected || { echo "rbs-seed-test: FAIL (#4250 nilable seed erased the nil arm)"; diff -u test/rbs-seed/nilable_return.expected "$$tmp/nr.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (#4250 nilable_return C did not compile)"; ok=0; fi; \
	;; \
	boxed_key_hash_seed) \
	$(SPINEL) test/rbs-seed/boxed_key_hash_seed.rb --rbs test/rbs-seed/sig -o "$$tmp/bkh" >/dev/null 2>"$$tmp/bkh.err" && \
	  "$$tmp/bkh" > "$$tmp/bkh.out" 2>/dev/null && cmp -s "$$tmp/bkh.out" test/rbs-seed/boxed_key_hash_seed.expected && \
	  SPINEL_GC_STRESS=1 "$$tmp/bkh" > "$$tmp/bkh.gc" 2>/dev/null && cmp -s "$$tmp/bkh.gc" test/rbs-seed/boxed_key_hash_seed.expected || { echo "rbs-seed-test: FAIL (an --rbs Hash[String, Integer] slot given a Hash with a boxed key: refused, or not the caller's Hash)"; sed -n 1,5p "$$tmp/bkh.err"; ok=0; }; \
	rm -f "$$tmp/bkh"; \
	;; \
	hash_nil_tail_seed) \
	$(SPINEL) test/rbs-seed/hash_nil_tail_seed.rb --rbs test/rbs-seed/sig -o "$$tmp/hnt" >/dev/null 2>"$$tmp/hnt.err" && \
	  "$$tmp/hnt" > "$$tmp/hnt.out" 2>/dev/null && cmp -s "$$tmp/hnt.out" test/rbs-seed/hash_nil_tail_seed.expected && \
	  SPINEL_GC_STRESS=1 "$$tmp/hnt" > "$$tmp/hnt.gc" 2>/dev/null && cmp -s "$$tmp/hnt.gc" test/rbs-seed/hash_nil_tail_seed.expected || { echo "rbs-seed-test: FAIL (an --rbs '-> Hash[String, String]?' method answering its Hash beside a nil: refused, or its C does not build)"; sed -n 1,5p "$$tmp/hnt.err"; ok=0; }; \
	rm -f "$$tmp/hnt"; \
	;; \
	boxed_hash_into_sym_seed) \
	$(SPINEL) test/rbs-seed/boxed_hash_into_sym_seed.rb --rbs test/rbs-seed/sig -o "$$tmp/bhs" >/dev/null 2>"$$tmp/bhs.err" && \
	  "$$tmp/bhs" > "$$tmp/bhs.out" 2>/dev/null && cmp -s "$$tmp/bhs.out" test/rbs-seed/boxed_hash_into_sym_seed.expected && \
	  SPINEL_GC_STRESS=1 "$$tmp/bhs" > "$$tmp/bhs.gc" 2>/dev/null && cmp -s "$$tmp/bhs.gc" test/rbs-seed/boxed_hash_into_sym_seed.expected || { echo "rbs-seed-test: FAIL (an --rbs Hash[Symbol, untyped] slot given a box: refused, or not the caller's Hash)"; sed -n 1,5p "$$tmp/bhs.err"; ok=0; }; \
	rm -f "$$tmp/bhs"; \
	;; \
	boxed_key_hash_return_paths) \
	$(SPINEL) test/rbs-seed/boxed_key_hash_return_paths.rb --rbs test/rbs-seed/sig -o "$$tmp/bkr" >/dev/null 2>"$$tmp/bkr.err" && \
	  "$$tmp/bkr" > "$$tmp/bkr.out" 2>/dev/null && cmp -s "$$tmp/bkr.out" test/rbs-seed/boxed_key_hash_return_paths.expected && \
	  SPINEL_GC_STRESS=1 "$$tmp/bkr" > "$$tmp/bkr.gc" 2>/dev/null && cmp -s "$$tmp/bkr.gc" test/rbs-seed/boxed_key_hash_return_paths.expected || { echo "rbs-seed-test: FAIL (an --rbs Hash[String, Integer] return with boxed keys on one of its paths: refused, or C that did not compile)"; sed -n 1,5p "$$tmp/bkr.err"; ok=0; }; \
	rm -f "$$tmp/bkr"; \
	;; \
	masgn_boxed_string_ivar) \
	$(SPINEL) test/rbs-seed/masgn_boxed_string_ivar.rb --rbs test/rbs-seed/sig -o "$$tmp/mbs" >/dev/null 2>"$$tmp/mbs.err" && \
	  "$$tmp/mbs" > "$$tmp/mbs.out" 2>/dev/null && cmp -s "$$tmp/mbs.out" test/rbs-seed/masgn_boxed_string_ivar.expected && \
	  SPINEL_GC_STRESS=1 "$$tmp/mbs" > "$$tmp/mbs.gc" 2>/dev/null && cmp -s "$$tmp/mbs.gc" test/rbs-seed/masgn_boxed_string_ivar.expected || { echo "rbs-seed-test: FAIL (a multiple assignment of a boxed String into --rbs String or String? ivars: C that did not compile, or the wrong value)"; sed -n 1,5p "$$tmp/mbs.err"; ok=0; }; \
	rm -f "$$tmp/mbs"; \
	;; \
	shared_rbs_string_return_refused) \
	$(SPINEL) test/rbs-seed/shared_rbs_string_return_refused.rb --rbs test/rbs-seed/sig -c --no-line-map -o "$$tmp/srsf.c" >/dev/null 2>"$$tmp/srsf.err" || \
	  { echo "rbs-seed-test: FAIL (a seeded String method whose tail is the handle was refused)"; sed -n 1,3p "$$tmp/srsf.err"; ok=0; }; \
	;; \
	byref_string_param) \
	$(SPINEL) test/rbs-seed/byref_string_param.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/br.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/br.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/br" 2>"$$tmp/br.err"; then \
	  "$$tmp/br" > "$$tmp/br.out" 2>/dev/null; \
	  cmp -s "$$tmp/br.out" test/rbs-seed/byref_string_param.expected || { echo "rbs-seed-test: FAIL (a String seed on a mutated param dropped the caller's appends)"; diff -u test/rbs-seed/byref_string_param.expected "$$tmp/br.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (byref_string_param C did not compile)"; ok=0; fi; \
	;; \
	shared_handle_nonunique_callee) \
	$(SPINEL) test/rbs-seed/shared_handle_nonunique_callee.rb --rbs test/rbs-seed/sig -o "$$tmp/shn" >/dev/null 2>&1 && \
	  "$$tmp/shn" > "$$tmp/shn.out" 2>/dev/null && cmp -s "$$tmp/shn.out" test/rbs-seed/shared_handle_nonunique_callee.expected || { echo "rbs-seed-test: FAIL (#6065 an untyped seed's handle lost at a callee whose name two modules define)"; ok=0; }; \
	;; \
	colliding_class_pin) \
	$(SPINEL) test/rbs-seed/colliding_class_pin.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/cp.c" 2>/dev/null; \
	grep -Eq '$(STR_SLOT_RE)[[:space:]]*iv_rtag' "$$tmp/cp.c" || { echo "rbs-seed-test: FAIL (collision-renamed class seed not applied)"; ok=0; }; \
	grep -Eq 'sp_RbVal[[:space:]]+sp_Blue__Base_btag' "$$tmp/cp.c" || { echo "rbs-seed-test: FAIL (poly union return seed not pinned)"; ok=0; }; \
	grep -Eq '$(STR_SLOT_RE)[[:space:]]*iv_itag' "$$tmp/cp.c" || { echo "rbs-seed-test: FAIL (seed for class nested in a renamed class not applied)"; ok=0; }; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/cp.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/cp" 2>"$$tmp/cp.err"; then \
	  "$$tmp/cp" > "$$tmp/cp.out" 2>/dev/null; \
	  cmp -s "$$tmp/cp.out" test/rbs-seed/colliding_class_pin.expected || { echo "rbs-seed-test: FAIL (colliding_class_pin output mismatch)"; diff -u test/rbs-seed/colliding_class_pin.expected "$$tmp/cp.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (colliding_class_pin C did not compile)"; ok=0; fi; \
	;; \
	return_hash_variant) \
	$(SPINEL) test/rbs-seed/return_hash_variant.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/rh.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/rh.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/rh" 2>"$$tmp/rh.err"; then \
	  "$$tmp/rh" > "$$tmp/rh.out" 2>/dev/null; \
	  cmp -s "$$tmp/rh.out" test/rbs-seed/return_hash_variant.expected || { echo "rbs-seed-test: FAIL (#4095 declared-return hash variant output mismatch)"; diff -u test/rbs-seed/return_hash_variant.expected "$$tmp/rh.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (#4095 declared-return hash variant C did not compile)"; ok=0; fi; \
	;; \
	writer_poly_narrowing) \
	$(SPINEL) test/rbs-seed/writer_poly_narrowing.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/wp.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/wp.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/wp" 2>"$$tmp/wp.err"; then \
	  "$$tmp/wp" > "$$tmp/wp.out" 2>/dev/null; \
	  cmp -s "$$tmp/wp.out" test/rbs-seed/writer_poly_narrowing.expected || { echo "rbs-seed-test: FAIL (#4093 attr-writer poly narrowing output mismatch)"; diff -u test/rbs-seed/writer_poly_narrowing.expected "$$tmp/wp.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (#4093 attr-writer poly narrowing C did not compile)"; ok=0; fi; \
	;; \
	nilable_scalar_hash_key) \
	$(SPINEL) test/rbs-seed/nilable_scalar_hash_key.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/nk.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/nk.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/nk" 2>"$$tmp/nk.err"; then \
	  "$$tmp/nk" > "$$tmp/nk.out" 2>/dev/null; \
	  cmp -s "$$tmp/nk.out" test/rbs-seed/nilable_scalar_hash_key.expected || { echo "rbs-seed-test: FAIL (a nilable scalar seed's nil is a different Hash key than a literal nil)"; diff -u test/rbs-seed/nilable_scalar_hash_key.expected "$$tmp/nk.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (nilable_scalar_hash_key C did not compile)"; ok=0; fi; \
	;; \
	void_block_tail) \
	$(SPINEL) test/rbs-seed/void_block_tail.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/v.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/v.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/v" 2>"$$tmp/v.err"; then \
	  "$$tmp/v" > "$$tmp/v.out" 2>/dev/null; \
	  cmp -s "$$tmp/v.out" test/rbs-seed/void_block_tail.expected || { echo "rbs-seed-test: FAIL (void block tail output mismatch)"; diff -u test/rbs-seed/void_block_tail.expected "$$tmp/v.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (void-returning call as proc tail: C did not compile)"; ok=0; fi; \
	;; \
	map_untyped_poly) \
	$(SPINEL) test/rbs-seed/map_untyped_poly.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/mu.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/mu.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/mu" 2>"$$tmp/mu.err"; then \
	  "$$tmp/mu" > "$$tmp/mu.out" 2>/dev/null; \
	  cmp -s "$$tmp/mu.out" test/rbs-seed/map_untyped_poly.expected || { echo "rbs-seed-test: FAIL (untyped map-into-poly output mismatch)"; diff -u test/rbs-seed/map_untyped_poly.expected "$$tmp/mu.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (untyped map result boxed as sp_box_int: C did not compile)"; ok=0; fi; \
	;; \
	nilable_elem_array_return) \
	$(SPINEL) test/rbs-seed/nilable_elem_array_return.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/nea.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/nea.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/nea" 2>"$$tmp/nea.err"; then \
	  "$$tmp/nea" > "$$tmp/nea.out" 2>/dev/null; \
	  cmp -s "$$tmp/nea.out" test/rbs-seed/nilable_elem_array_return.expected || { echo "rbs-seed-test: FAIL (an Array[Integer] seed CAST a poly array whose element inferred Integer?)"; diff -u test/rbs-seed/nilable_elem_array_return.expected "$$tmp/nea.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (nilable_elem_array_return C did not compile)"; ok=0; fi; \
	;; \
	int_grows_bignum) \
	$(SPINEL) test/rbs-seed/int_grows_bignum.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/ig.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/ig.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/ig" 2>"$$tmp/ig.err"; then \
	  "$$tmp/ig" > "$$tmp/ig.out" 2>/dev/null; \
	  cmp -s "$$tmp/ig.out" test/rbs-seed/int_grows_bignum.expected || { echo "rbs-seed-test: FAIL (an RBS Integer return truncated a bignum body)"; diff -u test/rbs-seed/int_grows_bignum.expected "$$tmp/ig.out" | head -20; ok=0; }; \
	else echo "rbs-seed-test: FAIL (int_grows_bignum C did not compile)"; ok=0; fi; \
	;; \
	capture_civ_array) \
	$(SPINEL) test/rbs-seed/capture_civ_array.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/cca.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/cca.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/cca" 2>"$$tmp/cca.err"; then \
	  "$$tmp/cca" > "$$tmp/cca.out" 2>/dev/null; \
	  cmp -s "$$tmp/cca.out" test/rbs-seed/capture_civ_array.expected || { echo "rbs-seed-test: FAIL (#1827 typed-array return pin output mismatch)"; diff -u test/rbs-seed/capture_civ_array.expected "$$tmp/cca.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (#1827 Array[String] return pin: C did not compile)"; ok=0; fi; \
	;; \
	memo_civ_hash) \
	$(SPINEL) test/rbs-seed/memo_civ_hash.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/mh.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/mh.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/mh" 2>"$$tmp/mh.err"; then \
	  "$$tmp/mh" > "$$tmp/mh.out" 2>/dev/null; \
	  cmp -s "$$tmp/mh.out" test/rbs-seed/memo_civ_hash.expected || { echo "rbs-seed-test: FAIL (#3779 memoized class-ivar hash pin output mismatch)"; diff -u test/rbs-seed/memo_civ_hash.expected "$$tmp/mh.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (#3779 memoized class-ivar hash pin: C did not compile)"; ok=0; fi; \
	;; \
	block_param_hash_widen) \
	$(SPINEL) test/rbs-seed/block_param_hash_widen.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/bw.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/bw.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/bw" 2>"$$tmp/bw.err"; then \
	  "$$tmp/bw" > "$$tmp/bw.out" 2>/dev/null; \
	  cmp -s "$$tmp/bw.out" test/rbs-seed/block_param_hash_widen.expected || { echo "rbs-seed-test: FAIL (#4100 block param over an untyped receiver widened the hash it writes into)"; diff -u test/rbs-seed/block_param_hash_widen.expected "$$tmp/bw.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (#4100 widened block param: C did not compile)"; ok=0; fi; \
	;; \
	settle_drop_keeps_unrelated_pins) \
	$(SPINEL) test/rbs-seed/settle_drop_keeps_unrelated_pins.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/sdk.c" 2>/dev/null; \
	grep -q 'sp_SdkColumnSet_add(sp_SdkColumnSet \* *self, sp_FloatArray \* lv_col_tr' "$$tmp/sdk.c" || { echo "rbs-seed-test: FAIL (a parameter seed dropped on the settled types boxed an unrelated method's parameters)"; ok=0; }; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/sdk.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/sdk" 2>"$$tmp/sdk.err"; then \
	  "$$tmp/sdk" > "$$tmp/sdk.out" 2>/dev/null && \
	    cmp -s "$$tmp/sdk.out" test/rbs-seed/settle_drop_keeps_unrelated_pins.expected || { echo "rbs-seed-test: FAIL (settle_drop_keeps_unrelated_pins failed or output differs from CRuby)"; ok=0; }; \
	else echo "rbs-seed-test: FAIL (settle_drop_keeps_unrelated_pins: C did not compile)"; ok=0; fi; \
	;; \
	array_ret_ivar_seed_transient_box) \
	$(SPINEL) test/rbs-seed/array_ret_ivar_seed_transient_box.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/rst.c" 2>/dev/null; \
	grep -q 'sp_IntArray \* sp_SeedBoxRetPlan_row(' "$$tmp/rst.c" || { echo "rbs-seed-test: FAIL (an Array return seed gave way to a box that settled as its own form)"; ok=0; }; \
	grep -q 'sp_IntArray \* iv_last;' "$$tmp/rst.c" || { echo "rbs-seed-test: FAIL (an Array ivar pin gave way to a box that settled as its own form)"; ok=0; }; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/rst.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/rst" 2>"$$tmp/rst.err"; then \
	  "$$tmp/rst" > "$$tmp/rst.out" 2>/dev/null && \
	    cmp -s "$$tmp/rst.out" test/rbs-seed/array_ret_ivar_seed_transient_box.expected || { echo "rbs-seed-test: FAIL (array_ret_ivar_seed_transient_box failed or output differs from CRuby)"; ok=0; }; \
	else echo "rbs-seed-test: FAIL (array_ret_ivar_seed_transient_box: C did not compile)"; ok=0; fi; \
	;; \
	array_param_seed_transient_box) \
	$(SPINEL) test/rbs-seed/array_param_seed_transient_box.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/pst.c" 2>/dev/null; \
	grep -q 'sp_SeedBoxPair_s_combine(sp_IntArray \* lv_ci, sp_IntArray \* lv_cj)' "$$tmp/pst.c" || { echo "rbs-seed-test: FAIL (an Array parameter seed gave way to a box that settled as its own form)"; ok=0; }; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/pst.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/pst" 2>"$$tmp/pst.err"; then \
	  "$$tmp/pst" > "$$tmp/pst.out" 2>/dev/null && \
	    cmp -s "$$tmp/pst.out" test/rbs-seed/array_param_seed_transient_box.expected || { echo "rbs-seed-test: FAIL (array_param_seed_transient_box failed or output differs from CRuby)"; ok=0; }; \
	else echo "rbs-seed-test: FAIL (array_param_seed_transient_box: C did not compile)"; ok=0; fi; \
	;; \
	hash_kind_arg_boundary) \
	$(SPINEL) test/rbs-seed/hash_kind_arg_boundary.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/hk.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/hk.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/hk" 2>"$$tmp/hk.err"; then \
	  "$$tmp/hk" > "$$tmp/hk.out" 2>/dev/null; \
	  cmp -s "$$tmp/hk.out" test/rbs-seed/hash_kind_arg_boundary.expected || { echo "rbs-seed-test: FAIL (#3994 hash-kind argument boundary output mismatch)"; diff -u test/rbs-seed/hash_kind_arg_boundary.expected "$$tmp/hk.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (#3994 hash-kind argument boundary: C did not compile)"; ok=0; fi; \
	;; \
	strbuf_ivar_write_value) \
	$(SPINEL) test/rbs-seed/strbuf_ivar_write_value.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/sw.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/sw.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/sw" 2>"$$tmp/sw.err"; then \
	  "$$tmp/sw" > "$$tmp/sw.out" 2>/dev/null; \
	  cmp -s "$$tmp/sw.out" test/rbs-seed/strbuf_ivar_write_value.expected || { echo "rbs-seed-test: FAIL (#3993 strbuf ivar write-value output mismatch)"; diff -u test/rbs-seed/strbuf_ivar_write_value.expected "$$tmp/sw.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (#3993 strbuf ivar write in value position: C did not compile)"; ok=0; fi; \
	;; \
	poly_array_ivar) \
	$(SPINEL) test/rbs-seed/poly_array_ivar.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/pa.c" 2>/dev/null; \
	grep -Eq 'sp_PolyArray[[:space:]]*\*[[:space:]]*iv_kids' "$$tmp/pa.c" || { echo "rbs-seed-test: FAIL (poly_array ivar seed dropped)"; ok=0; }; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/pa.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/pa" 2>"$$tmp/pa.err"; then \
	  "$$tmp/pa" > "$$tmp/pa.out" 2>/dev/null; \
	  cmp -s "$$tmp/pa.out" test/rbs-seed/poly_array_ivar.expected || { echo "rbs-seed-test: FAIL (poly_array ivar output mismatch)"; ok=0; }; \
	else echo "rbs-seed-test: FAIL (poly_array ivar: C did not compile)"; ok=0; fi; \
	;; \
	pinned_container) \
	$(SPINEL) test/rbs-seed/pinned_container.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/pc.c" 2>/dev/null; \
	grep -Eq 'sp_PolyArray[[:space:]]*\*[[:space:]]*iv_kids' "$$tmp/pc.c" || { echo "rbs-seed-test: FAIL (ivar seed pin lost to fixpoint inference)"; ok=0; }; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/pc.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/pc" 2>"$$tmp/pc.err"; then \
	  "$$tmp/pc" > "$$tmp/pc.out" 2>/dev/null; \
	  cmp -s "$$tmp/pc.out" test/rbs-seed/pinned_container.expected || { echo "rbs-seed-test: FAIL (pinned container output mismatch)"; diff -u test/rbs-seed/pinned_container.expected "$$tmp/pc.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (pinned container: C did not compile)"; ok=0; fi; \
	;; \
	nilable_arg_group_by) \
	$(SPINEL) test/rbs-seed/nilable_arg_group_by.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/gb.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/gb.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/gb" 2>"$$tmp/gb.err"; then \
	  "$$tmp/gb" > "$$tmp/gb.out" 2>/dev/null; \
	  cmp -s "$$tmp/gb.out" test/rbs-seed/nilable_arg_group_by.expected || { echo "rbs-seed-test: FAIL (#2438 nilable-arg group_by output mismatch)"; diff -u test/rbs-seed/nilable_arg_group_by.expected "$$tmp/gb.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (#2438 nilable-arg group_by: C did not compile)"; ok=0; fi; \
	;; \
	inherited_pin_conflict) \
	$(SPINEL) test/rbs-seed/inherited_pin_conflict.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/ipc.c" 2>"$$tmp/ipc.warn"; \
	grep -q "ivar pin @id dropped on Thing" "$$tmp/ipc.warn" || { echo "rbs-seed-test: FAIL (#1871 conflicting inherited pin didn't warn)"; ok=0; }; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/ipc.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/ipc" 2>"$$tmp/ipc.err"; then \
	  "$$tmp/ipc" > "$$tmp/ipc.out" 2>/dev/null; \
	  cmp -s "$$tmp/ipc.out" test/rbs-seed/inherited_pin_conflict.expected || { echo "rbs-seed-test: FAIL (#1871 inherited-pin output mismatch)"; diff -u test/rbs-seed/inherited_pin_conflict.expected "$$tmp/ipc.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (#1871 inherited pin conflict: C did not compile)"; ok=0; fi; \
	;; \
	override_family_ret) \
	$(SPINEL) test/rbs-seed/override_family_ret.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/ofr.c" 2>/dev/null; \
	$(CC) -fsyntax-only -Ilib "$$tmp/ofr.c" 2>/dev/null || { echo "rbs-seed-test: FAIL (#3203 override-family return seed split decl/call-site repr)"; ok=0; }; \
	;; \
	untyped_array_ret) \
	$(SPINEL) test/rbs-seed/untyped_array_ret.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/ua.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/ua.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/ua" 2>"$$tmp/ua.err"; then \
	  "$$tmp/ua" > "$$tmp/ua.out" 2>/dev/null; \
	  cmp -s "$$tmp/ua.out" test/rbs-seed/untyped_array_ret.expected || { echo "rbs-seed-test: FAIL (#3279 untyped-array return output mismatch)"; diff -u test/rbs-seed/untyped_array_ret.expected "$$tmp/ua.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (#3279 untyped-array return: C did not compile)"; ok=0; fi; \
	;; \
	yield_union_hash_obj) \
	$(SPINEL) test/rbs-seed/yield_union_hash_obj.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/yu.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/yu.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/yu" 2>"$$tmp/yu.err"; then \
	  "$$tmp/yu" > "$$tmp/yu.out" 2>/dev/null; \
	  cmp -s "$$tmp/yu.out" test/rbs-seed/yield_union_hash_obj.expected || { echo "rbs-seed-test: FAIL (#3278 yield-union output mismatch)"; diff -u test/rbs-seed/yield_union_hash_obj.expected "$$tmp/yu.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (#3278 yield-union: C did not compile)"; ok=0; fi; \
	;; \
	nilable_scalar_ivar) \
	$(SPINEL) test/rbs-seed/nilable_scalar_ivar.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/ns.c" 2>/dev/null; \
	grep -Eq 'sp_RbVal[[:space:]]+iv_f;' "$$tmp/ns.c" || { echo "rbs-seed-test: FAIL (#3412: bool? pinned a slot with no nil)"; ok=0; }; \
	grep -Eq 'sp_RbVal[[:space:]]+iv_y;' "$$tmp/ns.c" || { echo "rbs-seed-test: FAIL (#3412: Symbol? pinned a slot with no nil)"; ok=0; }; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/ns.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/ns" 2>"$$tmp/ns.err"; then \
	  "$$tmp/ns" > "$$tmp/ns.out" 2>/dev/null; \
	  cmp -s "$$tmp/ns.out" test/rbs-seed/nilable_scalar_ivar.expected || { echo "rbs-seed-test: FAIL (#3412 nilable-scalar ivar output mismatch)"; diff -u test/rbs-seed/nilable_scalar_ivar.expected "$$tmp/ns.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (#3412 nilable-scalar ivar: C did not compile)"; ok=0; fi; \
	;; \
	nilable_scalar_ret) \
	$(SPINEL) test/rbs-seed/nilable_scalar_ret.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/nr.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/nr.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/nr" 2>"$$tmp/nr.err"; then \
	  "$$tmp/nr" > "$$tmp/nr.out" 2>/dev/null; \
	  cmp -s "$$tmp/nr.out" test/rbs-seed/nilable_scalar_ret.expected || { echo "rbs-seed-test: FAIL (#3458 nilable-scalar return output mismatch)"; diff -u test/rbs-seed/nilable_scalar_ret.expected "$$tmp/nr.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (#3458 nilable-scalar return: C did not compile)"; ok=0; fi; \
	;; \
	nilable_scalar_arg) \
	$(SPINEL) test/rbs-seed/nilable_scalar_arg.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/na.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/na.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/na" 2>"$$tmp/na.err"; then \
	  "$$tmp/na" > "$$tmp/na.out" 2>/dev/null; \
	  cmp -s "$$tmp/na.out" test/rbs-seed/nilable_scalar_arg.expected || { echo "rbs-seed-test: FAIL (#3465 nilable-scalar arg output mismatch)"; diff -u test/rbs-seed/nilable_scalar_arg.expected "$$tmp/na.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (#3465 nilable-scalar arg: C did not compile)"; ok=0; fi; \
	;; \
	ancestor_into_subclass_ret) \
	if $(SPINEL) test/rbs-seed/ancestor_into_subclass_ret.rb --rbs test/rbs-seed/sig -o "$$tmp/ais" >/dev/null 2>"$$tmp/ais.err"; then \
	  echo "rbs-seed-test: FAIL (#7278 an ancestor returned under a subclass return seed compiled)"; ok=0; fi; \
	[ "$$(grep -c 'AisRepo#restore is declared to return AisUser but this returns AisBase' "$$tmp/ais.err")" = 1 ] || { echo "rbs-seed-test: FAIL (#7278 the ancestor-into-subclass return was not reported once)"; sed -n 1,5p "$$tmp/ais.err"; ok=0; }; \
	grep -q 'AisRepo#plain' "$$tmp/ais.err" && { echo "rbs-seed-test: FAIL (#7278 a subclass into an ancestor return was reported)"; ok=0; }; \
	;; \
	subclass_into_ancestor_slot) \
	$(SPINEL) test/rbs-seed/subclass_into_ancestor_slot.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/sa.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib -Werror=incompatible-pointer-types "$$tmp/sa.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/sa" 2>"$$tmp/sa.err"; then \
	  "$$tmp/sa" > "$$tmp/sa.out" 2>/dev/null; \
	  cmp -s "$$tmp/sa.out" test/rbs-seed/subclass_into_ancestor_slot.expected || { echo "rbs-seed-test: FAIL (#3418 ancestor-slot output mismatch)"; diff -u test/rbs-seed/subclass_into_ancestor_slot.expected "$$tmp/sa.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (#3418: emitted C is not pointer-typeclean -- GCC 14+ rejects it outright)"; sed -n 1,20p "$$tmp/sa.err"; ok=0; fi; \
	;; \
	seeded_param_converted_arg_rooted) \
	$(SPINEL) test/rbs-seed/seeded_param_converted_arg_rooted.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/cvr.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/cvr.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/cvr" 2>"$$tmp/cvr.err"; then \
	  for st in 0 2; do \
	    SPINEL_GC_STRESS=$$st $(TIMEOUT60) "$$tmp/cvr" > "$$tmp/cvr.out" 2>/dev/null && \
	      cmp -s "$$tmp/cvr.out" test/rbs-seed/seeded_param_converted_arg_rooted.expected || { echo "rbs-seed-test: FAIL (a boxed array converted for an --rbs Array[Float] parameter was not rooted across sp_<C>_new, SPINEL_GC_STRESS=$$st)"; ok=0; }; \
	  done; \
	else echo "rbs-seed-test: FAIL (seeded_param_converted_arg_rooted: C did not compile)"; sed -n 1,10p "$$tmp/cvr.err"; ok=0; fi; \
	;; \
	seed_check) \
	$(SPINEL) test/rbs-seed/seed_check.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/sk.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) -DSP_RBS_CHECK "$$tmp/sk.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/sk" 2>"$$tmp/sk.err"; then \
	  "$$tmp/sk" > "$$tmp/sk.out" 2>&1; \
	  cmp -s "$$tmp/sk.out" test/rbs-seed/seed_check.expected || { echo "rbs-seed-test: FAIL (seed check fired on an honest seed)"; diff -u test/rbs-seed/seed_check.expected "$$tmp/sk.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (seed_check: C did not compile)"; ok=0; fi; \
	;; \
	seed_check_bad) \
	$(SPINEL) test/rbs-seed/seed_check_bad.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/skb.c" 2>/dev/null; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) -DSP_RBS_CHECK "$$tmp/skb.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/skb" 2>"$$tmp/skb.err"; then \
	  if "$$tmp/skb" > "$$tmp/skb.out" 2>&1; then echo "rbs-seed-test: FAIL (a contradicted seed did NOT abort under -DSP_RBS_CHECK)"; ok=0; \
	  else grep -q "seed violated" "$$tmp/skb.out" || { echo "rbs-seed-test: FAIL (contradicted seed aborted without naming the seed)"; sed -n 1,5p "$$tmp/skb.out"; ok=0; }; fi; \
	else echo "rbs-seed-test: FAIL (seed_check_bad: C did not compile)"; ok=0; fi; \
	;; \
	seed_contradiction) \
	if $(SPINEL) test/rbs-seed/seed_contradiction.rb --rbs test/rbs-seed/sig \
	     -c --no-line-map -o "$$tmp/sx.c" >"$$tmp/sx.out" 2>&1; then \
	  echo "rbs-seed-test: FAIL (a statically contradicted seed compiled)"; ok=0; \
	else grep -q "seed contradicted" "$$tmp/sx.out" || { echo "rbs-seed-test: FAIL (contradicted seed rejected without saying why)"; sed -n 1,5p "$$tmp/sx.out"; ok=0; }; fi; \
	;; \
	seed_contradiction_kwarg) \
	if $(SPINEL) test/rbs-seed/seed_contradiction_kwarg.rb --rbs test/rbs-seed/sig \
	     -c --no-line-map -o "$$tmp/sxk.c" >"$$tmp/sxk.out" 2>&1; then \
	  echo "rbs-seed-test: FAIL (a contradicted seed on a KEYWORD argument compiled)"; ok=0; \
	else \
	  grep -q "parameter show_read of show is declared String but this call passes bool" "$$tmp/sxk.out" || { echo "rbs-seed-test: FAIL (true into a String? keyword was not refused as a contradicted seed)"; sed -n 1,5p "$$tmp/sxk.out"; ok=0; }; \
	  grep -q "parameter feed_id of feed is declared Integer but this call passes String" "$$tmp/sxk.out" || { echo "rbs-seed-test: FAIL (a String into an Integer? keyword was not refused as a contradicted seed)"; sed -n 1,5p "$$tmp/sxk.out"; ok=0; }; \
	fi; \
	;; \
	seed_decl_conflict) \
	if $(SPINEL) test/rbs-seed/seed_decl_conflict.rb --rbs test/rbs-seed/dup_sig \
	     -c --no-line-map -o "$$tmp/sdc.c" >"$$tmp/sdc.out" 2>&1; then \
	  echo "rbs-seed-test: FAIL (two different declarations of one method compiled)"; ok=0; \
	else grep -q "declares DupPaths.path twice with different signatures" "$$tmp/sdc.out" || { echo "rbs-seed-test: FAIL (a conflicting declaration was rejected without saying so)"; sed -n 1,4p "$$tmp/sdc.out"; ok=0; }; fi; \
	;; \
	seed_contradiction_arg) \
	if $(SPINEL) test/rbs-seed/seed_contradiction_arg.rb --rbs test/rbs-seed/sig \
	     -c --no-line-map -o "$$tmp/sxa.c" >"$$tmp/sxa.out" 2>&1; then \
	  echo "rbs-seed-test: FAIL (a contradicted seed on an ARGUMENT compiled)"; ok=0; \
	else grep -q "seed contradicted" "$$tmp/sxa.out" || { echo "rbs-seed-test: FAIL (contradicted argument rejected without saying why)"; sed -n 1,5p "$$tmp/sxa.out"; ok=0; }; fi; \
	;; \
	contradicted_returns) \
	for t in $(patsubst test/rbs-seed/%.rb,%,$(shell grep -l '^\# spinel: rbs-seed-contradicted-return$$' test/rbs-seed/*.rb)); do \
	  if $(SPINEL) test/rbs-seed/$$t.rb --rbs test/rbs-seed/sig \
	       -c --no-line-map -o "$$tmp/$$t.c" >"$$tmp/$$t.out" 2>&1; then \
	    echo "rbs-seed-test: FAIL (a contradicted RETURN seed compiled: $$t)"; ok=0; \
	  else grep -q "seed contradicted" "$$tmp/$$t.out" || { echo "rbs-seed-test: FAIL ($$t rejected without saying why)"; sed -n 1,5p "$$tmp/$$t.out"; ok=0; }; fi; \
	done; \
	;; \
	implicit_conv_no_method) \
	if $(SPINEL) test/rbs-seed/implicit_conv_no_method.rb \
	     -c --no-line-map -o "$$tmp/icnm.c" >"$$tmp/icnm.out" 2>&1; then \
	  echo "rbs-seed-test: FAIL (an object with no #to_str compiled into a String slot)"; ok=0; \
	else grep -q "no implicit conversion of Inert into String" "$$tmp/icnm.out" || { echo "rbs-seed-test: FAIL (missing #to_str rejected without saying why)"; sed -n 1,5p "$$tmp/icnm.out"; ok=0; }; fi; \
	;; \
	typed_slot_block_key) \
	if $(SPINEL) test/rbs-seed/typed_slot_block_key.rb \
	     -c --no-line-map -o "$$tmp/tsbk.c" >"$$tmp/tsbk.out" 2>&1; then \
	  echo "rbs-seed-test: FAIL (a foreign key reached a typed block parameter)"; ok=0; \
	else grep -q "a key of another class than the hash's keys" "$$tmp/tsbk.out" || { echo "rbs-seed-test: FAIL (foreign block key rejected without saying why)"; sed -n 1,5p "$$tmp/tsbk.out"; ok=0; }; fi; \
	;; \
	typed_slot_compare_obj) \
	if $(SPINEL) test/rbs-seed/typed_slot_compare_obj.rb \
	     -c --no-line-map -o "$$tmp/tsco.c" >"$$tmp/tsco.out" 2>&1; then \
	  echo "rbs-seed-test: FAIL (a comparing user object reached a typed Array slot)"; ok=0; \
	else grep -q "a user object defining == compared against a typed Array" "$$tmp/tsco.out" || { echo "rbs-seed-test: FAIL (comparing object rejected without saying why)"; sed -n 1,5p "$$tmp/tsco.out"; ok=0; }; fi; \
	;; \
	seeded_param_typed_array_mutation) \
	if $(SPINEL) test/rbs-seed/seeded_param_typed_array_mutation.rb --rbs test/rbs-seed/sig \
	     -c --no-line-map -o "$$tmp/stam.c" >"$$tmp/stam.out" 2>&1; then \
	  echo "rbs-seed-test: FAIL (a seeded general-Array parameter lost a held typed array's mutation)"; ok=0; \
	else grep -q "which the method mutates" "$$tmp/stam.out" || { echo "rbs-seed-test: FAIL (seeded array mutation rejected without saying why)"; sed -n 1,5p "$$tmp/stam.out"; ok=0; }; fi; \
	;; \
	rest_slot_unseeded) \
	$(SPINEL) test/rbs-seed/rest_slot_unseeded.rb --rbs test/rbs-seed/sig -o "$$tmp/rsu" >/dev/null 2>"$$tmp/rsu.err" && \
	  "$$tmp/rsu" > "$$tmp/rsu.out" 2>/dev/null && cmp -s "$$tmp/rsu.out" test/rbs-seed/rest_slot_unseeded.expected && \
	  SPINEL_GC_STRESS=1 "$$tmp/rsu" > "$$tmp/rsu.gc" 2>/dev/null && cmp -s "$$tmp/rsu.gc" test/rbs-seed/rest_slot_unseeded.expected || { echo "rbs-seed-test: FAIL (an --rbs optional positional on a def that gathers its arguments in a rest or keyword rest: C that does not compile, or a wrong answer)"; sed -n 1,5p "$$tmp/rsu.err"; ok=0; }; \
	rm -f "$$tmp/rsu"; \
	;; \
	seed_partial_signature) \
	$(SPINEL) test/rbs-seed/seed_partial_signature.rb --rbs test/rbs-seed/sig --warn-widen -o "$$tmp/sps" >/dev/null 2>"$$tmp/sps.err" && \
	  "$$tmp/sps" > "$$tmp/sps.out" 2>/dev/null && cmp -s "$$tmp/sps.out" test/rbs-seed/seed_partial_signature.expected || { echo "rbs-seed-test: FAIL (a signature with an optional positional, a rest parameter, a self return or keywords out of hash order: a seed went to the wrong slot or the wrong type)"; sed -n 1,5p "$$tmp/sps.err"; ok=0; }; \
	[ "$$(grep -c 'widened to untyped' "$$tmp/sps.err")" = 1 ] || { echo "rbs-seed-test: FAIL (the rest parameter is the one slot that widens; another did: an optional positional, a self return or a rest parameter dropped the seeds beside it)"; grep 'widened' "$$tmp/sps.err"; ok=0; }; \
	;; \
	rbs_parse_failure_stops_build) \
	if $(SPINEL) test/rbs-seed/rbs_parse_failure_stops_build.rb --rbs test/rbs-seed/broken_sig -o "$$tmp/rpf" >/dev/null 2>"$$tmp/rpf.err"; then \
	  echo "rbs-seed-test: FAIL (#11323 a signature file that does not parse was dropped and the build went on)"; ok=0; \
	else \
	  grep -q 'parse failed in test/rbs-seed/broken_sig/broken_sig_box.rbs' "$$tmp/rpf.err" && \
	  grep -q 'a signature file above did not parse' "$$tmp/rpf.err" || \
	  { echo "rbs-seed-test: FAIL (#11323 the error for a signature file that does not parse)"; sed -n 1,4p "$$tmp/rpf.err"; ok=0; }; \
	fi; \
	$(SPINEL) test/rbs-seed/rbs_parse_failure_stops_build.rb -o "$$tmp/rpf" >/dev/null 2>&1 && [ "$$("$$tmp/rpf")" = 42 ] || \
	  { echo "rbs-seed-test: FAIL (#11323 the program without --rbs)"; ok=0; }; \
	for d in 'sig$$(touch ran)' 'sig`touch ran`' 'sig"x'; do \
	  case "$(TEST_HOST_OS):$$d" in MINGW*'"'*|MSYS*'"'*) continue ;; esac; \
	  mkdir "$$tmp/$$d" && cp test/rbs-seed/broken_sig/broken_sig_box.rbs "$$tmp/$$d/"; \
	  (cd "$$tmp" && "$(CURDIR)/$(SPINEL)" "$(CURDIR)/test/rbs-seed/rbs_parse_failure_stops_build.rb" --rbs "$$d" -o rpf) >/dev/null 2>"$$tmp/rpf.err"; \
	  grep -qF "parse failed in $$d/broken_sig_box.rbs" "$$tmp/rpf.err" || \
	    { echo "rbs-seed-test: FAIL (--rbs $$d did not reach the extractor as one path)"; sed -n 1,2p "$$tmp/rpf.err"; ok=0; }; \
	done; \
	[ ! -e "$$tmp/ran" ] || { echo "rbs-seed-test: FAIL (the shell ran a command substitution in an --rbs path)"; ok=0; }; \
	;; \
	strict_rbs_ok) \
	$(SPINEL) test/rbs-seed/strict_rbs_ok.rb --rbs test/rbs-seed/sig --strict-rbs \
	  -c --no-line-map -o "$$tmp/sro.c" 2>"$$tmp/sro.err"; \
	if grep -q "warning:.*RBS\|warning: --rbs" "$$tmp/sro.err"; then echo "rbs-seed-test: FAIL (strict_rbs_ok dropped an annotation)"; cat "$$tmp/sro.err"; ok=0; fi; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/sro.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/sro" 2>"$$tmp/sro.cc"; then \
	  "$$tmp/sro" > "$$tmp/sro.out" 2>/dev/null && \
	  cmp -s "$$tmp/sro.out" test/rbs-seed/strict_rbs_ok.expected || { echo "rbs-seed-test: FAIL (strict_rbs_ok output mismatch)"; diff -u test/rbs-seed/strict_rbs_ok.expected "$$tmp/sro.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (strict_rbs_ok: failed under --strict-rbs)"; sed -n 1,10p "$$tmp/sro.err" "$$tmp/sro.cc"; ok=0; fi; \
	;; \
	strict_rbs_contradictions) \
	if $(SPINEL) test/rbs-seed/strict_rbs_contradictions.rb --rbs test/rbs-seed/sig --strict-rbs \
	     -c --no-line-map -o "$$tmp/src.c" >"$$tmp/src.out" 2>&1; then \
	  echo "rbs-seed-test: FAIL (strict_rbs_contradictions compiled under --strict-rbs)"; ok=0; \
	else \
	  grep -q 'strict_rbs_contradictions.rb:54: --strict-rbs:.*parameter h of send_headers is declared Hash\[String, String\] but this call passes Hash\[String, Integer\]' "$$tmp/src.out" && \
	  grep -q 'strict_rbs_contradictions.rb:55: --strict-rbs:.*parameter h of send_headers is declared Hash\[String, String\] but this call passes Hash\[String, untyped\]' "$$tmp/src.out" && \
	  grep -q 'strict_rbs_contradictions.rb:56: --strict-rbs:.*parameter h of send_headers is declared Hash\[String, String\] but this call passes Hash\[untyped, untyped\]' "$$tmp/src.out" && \
	  grep -q 'strict_rbs_contradictions.rb:57: --strict-rbs:.*parameter h of send_headers is declared Hash\[String, String\] but this call passes untyped' "$$tmp/src.out" && \
	  grep -q 'strict_rbs_contradictions.rb:35: --strict-rbs:.*StrictBadApi#mixed_return is declared to return Hash\[String, String\] but this returns Hash\[String, untyped\]' "$$tmp/src.out" && \
	  grep -q 'strict_rbs_contradictions.rb:39: --strict-rbs:.*@headers is declared Hash\[String, String\] but this assigns Hash\[String, Integer\]' "$$tmp/src.out" && \
	  grep -q 'strict_rbs_contradictions.rb:60: --strict-rbs: inline RBS annotation contradicted: parameter h of inline_send is declared Hash\[String, String\] at test/rbs-seed/strict_rbs_contradictions.rb:42 but this call passes Hash\[String, Integer\]' "$$tmp/src.out" && \
	  grep -q 'strict_rbs_contradictions.rb:61: --strict-rbs:.*parameter obj of initialize is declared StrictBadFoo but this call passes StrictBadBar' "$$tmp/src.out" && \
	  grep -q 'strict_rbs_contradictions.rb:15: --strict-rbs: ivar pin @id on StrictBadChild (declared Integer) dropped: ancestor StrictBadParent holds it as untyped' "$$tmp/src.out" || \
	  { echo "rbs-seed-test: FAIL (strict_rbs_contradictions missing expected --strict-rbs diagnostics)"; cat "$$tmp/src.out"; ok=0; }; \
	fi; \
	$(SPINEL) test/rbs-seed/strict_rbs_contradictions.rb --rbs test/rbs-seed/sig \
	  -c --no-line-map -o "$$tmp/src_default.c" 2>"$$tmp/src_default.err" || \
	  { echo "rbs-seed-test: FAIL (strict_rbs_contradictions broke default --rbs mode)"; sed -n 1,5p "$$tmp/src_default.err"; ok=0; }; \
	;; \
	*) echo "rbs-seed-test: FAIL (no check named $*)"; ok=0 ;; \
	esac; } > "$$tmp/log" 2>&1; \
	cat "$$tmp/log"; rm -rf "$$tmp"; echo $$ok > $@
build/rbs-seed-results/%.run: FORCE | rbs-seed-extractor $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@mkdir -p $(@D); tmp=$$(mktemp -d /tmp/spinel-rbsseed.XXXXXX); ok=1; t=$*; \
	{ \
	  $(SPINEL) test/rbs-seed/$$t.rb --rbs test/rbs-seed/sig -c --no-line-map -o "$$tmp/$$t.c" 2>/dev/null; \
	  if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/$$t.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/$$t" 2>"$$tmp/$$t.err"; then \
	    "$$tmp/$$t" > "$$tmp/$$t.out" 2>/dev/null || { echo "rbs-seed-test: FAIL ($$t exited nonzero)"; ok=0; }; \
	    cmp -s "$$tmp/$$t.out" test/rbs-seed/$$t.expected || { echo "rbs-seed-test: FAIL ($$t output mismatch)"; diff -u test/rbs-seed/$$t.expected "$$tmp/$$t.out" || true; ok=0; }; \
	  else echo "rbs-seed-test: FAIL ($$t: C did not compile)"; sed -n 1,10p "$$tmp/$$t.err"; ok=0; fi; \
	} > "$$tmp/log" 2>&1; \
	cat "$$tmp/log"; rm -rf "$$tmp"; echo $$ok > $@
endif

# ---- inline RBS comments (docs/inline-rbs.md) ----
# Each `parity` check compiles one program twice: with its inline annotations,
# and with --no-inline-rbs plus a .rbs directory saying the same thing. The C
# must be identical byte for byte (the SP_RBS_CHECK_TAG sites included), and
# must differ from the C compiled with neither, so an annotation that silently
# did nothing cannot pass. The binary then runs against the CRuby snapshot,
# exit status included. The other checks are the deliberate responses: errors
# that stop the compile, warnings that ignore an annotation whole, comments
# that are not annotations at all, and precedence against --rbs.
.PHONY: inline-rbs-no-parser-test
inline-rbs-test: inline-rbs-no-parser-test
inline-rbs-no-parser-test: $(SPINEL_NO_RBS)
	@tmp=$$(mktemp -d); ok=1; \
	trap 'rm -rf "$$tmp"' 0; \
	for tp in methods=methods.rb:8 warnings=warnings.rb:7 syntax_error=syntax_error.rb:3 false_positives=none; do \
	  t=$${tp%%=*}; at=$${tp#*=}; \
	  $(SPINEL_NO_RBS) test/inline-rbs/$$t.rb -c --no-line-map -o "$$tmp/i.c" 2>"$$tmp/i.err" || { echo "inline-rbs-no-parser-test: FAIL ($$t: compile failed)"; ok=0; }; \
	  $(SPINEL_NO_RBS) test/inline-rbs/$$t.rb --no-inline-rbs -c --no-line-map -o "$$tmp/n.c" 2>"$$tmp/n.err" || { echo "inline-rbs-no-parser-test: FAIL ($$t: disabled compile failed)"; ok=0; }; \
	  cmp -s "$$tmp/i.c" "$$tmp/n.c" || { echo "inline-rbs-no-parser-test: FAIL ($$t: annotations changed the C)"; ok=0; }; \
	  if grep -vq '^Wrote ' "$$tmp/n.err"; then echo "inline-rbs-no-parser-test: FAIL ($$t: disabled annotations produced diagnostics)"; ok=0; fi; \
	  if [ "$$at" = none ]; then \
	    if grep -vq '^Wrote ' "$$tmp/i.err"; then echo "inline-rbs-no-parser-test: FAIL ($$t: ordinary comments produced diagnostics)"; ok=0; fi; \
	  else \
	    grep -q "$$at: warning: inline RBS comments are not applied: .*without the rbs parser" "$$tmp/i.err" || { echo "inline-rbs-no-parser-test: FAIL ($$t: no located missing-parser warning)"; ok=0; }; \
	    [ "$$(grep -c 'warning: inline RBS' "$$tmp/i.err")" = 1 ] || { echo "inline-rbs-no-parser-test: FAIL ($$t: expected one warning)"; ok=0; }; \
	    if grep -Evq '^Wrote |warning: inline RBS comments are not applied:' "$$tmp/i.err"; then echo "inline-rbs-no-parser-test: FAIL ($$t: unexpected diagnostics)"; ok=0; fi; \
	  fi; \
	done; \
	if [ $$ok -eq 1 ]; then echo "inline-rbs-no-parser-test: pass"; else exit 1; fi

ifeq ($(wildcard $(RBS_INC)/rbs/parser.h),)
inline-rbs-test:
	@echo "inline-rbs-test: parser-backed cases skipped (vendor/rbs not fetched; run 'make deps')"
else
INLINE_RBS_PARITY := methods attrs association identity_reopen identity_collide check_honest hash_return_box builtin_classes relative_const_class multiline_signature optional_params forwarding_params
INLINE_RBS_CHECKS := false_positives ignored_symlink ignored_errors warnings syntax_error syntax_error_multiline syntax_error_rbs two_annotations precedence_agree precedence_disagree precedence_module_function reader_pin_precedence reader_pin_conflicts stray_rb override_family check_false off_switch \
                     placements duplicate_reopen_agree duplicate_reopen_disagree duplicate_nilable precedence_objarray duplicate_rbs_decl \
                     redefine_unannotated redefine_unannotated_req redefine_define_method redefine_class_eval redefine_ignored redefine_refused mixin_not_applied analyzer_warnings dump_ast_malformed \
                     contradiction_inline objarray_boxed desugared_warnings self_types_agree sclass_receiver_def uncalled_method
INLINE_RBS_PARITY += flag_types self_types optional_on_rest
INLINE_RBS_PARITY += type_variables
INLINE_RBS_PARITY += singleton_class_defs
INLINE_RBS_PARITY += block_types proc_types
INLINE_RBS_RESULTS := $(patsubst %,build/inline-rbs-results/%.par,$(INLINE_RBS_PARITY)) \
                      $(patsubst %,build/inline-rbs-results/%.res,$(INLINE_RBS_CHECKS))
inline-rbs-test: $(INLINE_RBS_RESULTS)
	@ok=1; for r in $(INLINE_RBS_RESULTS); do [ "$$(cat $$r)" = 1 ] || ok=0; done; \
	if [ $$ok -eq 1 ]; then echo "inline-rbs-test: pass"; else exit 1; fi
IRB := test/inline-rbs
# A warning says an annotation was not applied; tools/inline_rbs_ignored.sh
# proves it, by removing every annotation a compile warned about and getting
# the same C. Run in the check's own mode and in the corpus's.
IRB_IGNORED = for fl in "" --int-overflow=promote; do tools/inline_rbs_ignored.sh $(SPINEL) $(IRB)/$(1) $$fl || ok=0; done
build/inline-rbs-results/%.par: FORCE | rbs-seed-extractor $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@mkdir -p $(@D); tmp=$$(mktemp -d /tmp/spinel-inlinerbs.XXXXXX); ok=1; t=$*; \
	{ \
	  $(SPINEL) $(IRB)/$$t.rb -c --no-line-map -o "$$tmp/inline.c" 2>"$$tmp/inline.err" || { echo "inline-rbs-test: FAIL ($$t: the inline compile failed)"; sed -n 1,5p "$$tmp/inline.err"; ok=0; }; \
	  if [ "$$t" = association ]; then \
	    grep -q 'association.rb:10:3: warning: inline RBS' "$$tmp/inline.err" && [ "$$(grep -c 'warning: inline RBS' "$$tmp/inline.err")" = 1 ] || { echo "inline-rbs-test: FAIL (association: expected one unused leading attribute annotation)"; cat "$$tmp/inline.err"; ok=0; }; \
	    if grep -Evq '^Wrote |association.rb:10:3: warning: inline RBS' "$$tmp/inline.err"; then echo "inline-rbs-test: FAIL (association: unexpected diagnostics)"; cat "$$tmp/inline.err"; ok=0; fi; \
	    $(call IRB_IGNORED,association.rb); \
	  elif [ -s "$$tmp/inline.err" ] && grep -vq '^Wrote ' "$$tmp/inline.err"; then echo "inline-rbs-test: FAIL ($$t: the inline compile printed a diagnostic)"; sed -n 1,5p "$$tmp/inline.err"; ok=0; fi; \
	  $(SPINEL) $(IRB)/$$t.rb --no-inline-rbs --rbs $(IRB)/sig/$$t -c --no-line-map -o "$$tmp/rbs.c" >/dev/null 2>&1 || { echo "inline-rbs-test: FAIL ($$t: the --rbs compile failed)"; ok=0; }; \
	  $(SPINEL) $(IRB)/$$t.rb --no-inline-rbs -c --no-line-map -o "$$tmp/none.c" >/dev/null 2>&1 || { echo "inline-rbs-test: FAIL ($$t: the unannotated compile failed)"; ok=0; }; \
	  cmp -s "$$tmp/inline.c" "$$tmp/rbs.c" || { echo "inline-rbs-test: FAIL ($$t: inline RBS and the equivalent --rbs produce different C)"; diff "$$tmp/rbs.c" "$$tmp/inline.c" | head -10; ok=0; }; \
	  if cmp -s "$$tmp/inline.c" "$$tmp/none.c"; then echo "inline-rbs-test: FAIL ($$t: the annotations changed nothing)"; ok=0; fi; \
	  case $$t in \
	  identity_collide) \
	    grep -Eq 'sp_RbVal sp_Left__Item_weigh' "$$tmp/inline.c" || { echo "inline-rbs-test: FAIL (Left::Item#weigh did not take its annotation)"; ok=0; }; \
	    if grep -Eq 'sp_RbVal sp_Right__Item_weigh' "$$tmp/inline.c"; then echo "inline-rbs-test: FAIL (Left::Item's annotation pinned Right::Item)"; ok=0; fi ;; \
	  esac; \
	  if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/inline.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/$$t" 2>"$$tmp/cc.err"; then \
	    "$$tmp/$$t" > "$$tmp/out" 2>"$$tmp/err"; rc=$$?; \
	    [ $$rc -eq 0 ] || { echo "inline-rbs-test: FAIL ($$t exited $$rc; CRuby exits 0)"; ok=0; }; \
	    cmp -s "$$tmp/out" $(IRB)/$$t.expected || { echo "inline-rbs-test: FAIL ($$t output differs from CRuby)"; diff -u $(IRB)/$$t.expected "$$tmp/out" | head -10; ok=0; }; \
	    [ -s "$$tmp/err" ] && { echo "inline-rbs-test: FAIL ($$t wrote to stderr)"; sed -n 1,3p "$$tmp/err"; ok=0; }; \
	  else echo "inline-rbs-test: FAIL ($$t: C did not compile)"; sed -n 1,10p "$$tmp/cc.err"; ok=0; fi; \
	} > "$$tmp/log" 2>&1; \
	cat "$$tmp/log"; rm -rf "$$tmp"; echo $$ok > $@
build/inline-rbs-results/%.res: FORCE | rbs-seed-extractor $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@mkdir -p $(@D); tmp=$$(mktemp -d /tmp/spinel-inlinerbs.XXXXXX); ok=1; \
	{ case $* in \
	false_positives) \
	$(SPINEL) $(IRB)/false_positives.rb -c --no-line-map -o "$$tmp/a.c" 2>"$$tmp/a.err"; \
	$(SPINEL) $(IRB)/false_positives_plain.rb -c --no-line-map -o "$$tmp/b.c" >/dev/null 2>&1; \
	cmp -s "$$tmp/a.c" "$$tmp/b.c" || { echo "inline-rbs-test: FAIL (an ordinary comment was read as inline RBS)"; diff "$$tmp/b.c" "$$tmp/a.c" | head -10; ok=0; }; \
	if grep -vq '^Wrote ' "$$tmp/a.err"; then echo "inline-rbs-test: FAIL (an ordinary comment drew a diagnostic)"; sed -n 1,5p "$$tmp/a.err"; ok=0; fi; \
	;; \
	ignored_symlink) \
	cp $(IRB)/warnings_part.rb "$$tmp/before.rb"; \
	printf '%s\n' '#!/bin/sh' 'if [ -f "$$IRB_SYMLINK_CHECK/before" ]; then stage=after; else stage=before; fi' 'cp part.rb "$$IRB_SYMLINK_CHECK/$$stage" || exit 1' 'exec "$$IRB_SYMLINK_COMPILER" "$$@"' > "$$tmp/compiler"; chmod +x "$$tmp/compiler"; \
	for route in entry required; do \
	  mkdir "$$tmp/$$route" "$$tmp/$$route/check"; \
	  cp "$$tmp/before.rb" "$$tmp/$$route/target.rb"; \
	  mkdir "$$tmp/$$route/src"; ln -s "$$tmp/$$route/target.rb" "$$tmp/$$route/src/part.rb"; \
	  prog="$$tmp/$$route/src/part.rb"; \
	  if [ $$route = required ]; then printf '%s\n' 'require_relative "part"' 'p part_value' > "$$tmp/$$route/src/main.rb"; prog="$$tmp/$$route/src/main.rb"; fi; \
	  IRB_SYMLINK_CHECK="$$tmp/$$route/check" IRB_SYMLINK_COMPILER="$(abspath $(SPINEL))" tools/inline_rbs_ignored.sh "$$tmp/compiler" "$$prog" || { echo "inline-rbs-test: FAIL ($$route symlink: ignored-annotation check failed)"; ok=0; }; \
	  cmp -s "$$tmp/before.rb" "$$tmp/$$route/target.rb" || { echo "inline-rbs-test: FAIL ($$route symlink: the original target changed)"; ok=0; }; \
	  cmp -s "$$tmp/before.rb" "$$tmp/$$route/check/before" && [ -f "$$tmp/$$route/check/after" ] && ! grep -q '^#:' "$$tmp/$$route/check/after" || { echo "inline-rbs-test: FAIL ($$route symlink: no annotation was removed from the copy)"; ok=0; }; \
	done; \
	mkdir "$$tmp/outside" "$$tmp/outside/src"; cp "$$tmp/before.rb" "$$tmp/outside/target.rb"; \
	printf 'require_relative "%s"\np part_value\n' "$$tmp/outside/target.rb" > "$$tmp/outside/src/main.rb"; \
	if tools/inline_rbs_ignored.sh $(SPINEL) "$$tmp/outside/src/main.rb" > "$$tmp/outside/check.log" 2>&1; then echo "inline-rbs-test: FAIL (an absolute required file outside the copy was accepted)"; ok=0; fi; \
	grep -q 'outside the temporary copy' "$$tmp/outside/check.log" && cmp -s "$$tmp/before.rb" "$$tmp/outside/target.rb" || { echo "inline-rbs-test: FAIL (an absolute required file was not refused unchanged)"; cat "$$tmp/outside/check.log"; ok=0; }; \
	;; \
	ignored_errors) \
	mkdir "$$tmp/src" "$$tmp/shims"; cp $(IRB)/warnings_part.rb "$$tmp/src/part.rb"; \
	printf 'p 1\n' > "$$tmp/src/plain.rb"; \
	tools/inline_rbs_ignored.sh $(SPINEL) "$$tmp/src/plain.rb" || { echo "inline-rbs-test: FAIL (no warnings were treated as an error)"; ok=0; }; \
	for cmd in grep sed awk cat; do \
	  if [ "$$cmd" = awk ]; then \
	    real=$$(command -v awk); \
	    printf '#!/bin/sh\ncase "$$2" in lines=*) exit 2 ;; esac\nexec "%s" "$$@"\n' "$$real" > "$$tmp/shims/$$cmd"; \
	  else printf '%s\n' '#!/bin/sh' 'exit 2' > "$$tmp/shims/$$cmd"; fi; \
	  chmod +x "$$tmp/shims/$$cmd"; rc=0; \
	  PATH="$$tmp/shims:$$PATH" tools/inline_rbs_ignored.sh $(SPINEL) "$$tmp/src/part.rb" || rc=$$?; \
	  [ $$rc -eq 2 ] || { echo "inline-rbs-test: FAIL ($$cmd failure was not propagated: $$rc)"; ok=0; }; \
	  rm "$$tmp/shims/$$cmd"; \
	done; \
	;; \
	warnings) \
	for fl in "" --int-overflow=promote; do \
	ovdef=""; [ "$$fl" != --int-overflow=promote ] || ovdef=-DSP_INT_OVERFLOW_MODE_PROMOTE; \
	$(SPINEL) $(IRB)/warnings.rb $$fl -c --no-line-map -o "$$tmp/w.c" 2>"$$tmp/w.err" || { echo "inline-rbs-test: FAIL (an unapplied annotation stopped the compile)"; sed -n 1,5p "$$tmp/w.err"; ok=0; }; \
	$(SPINEL) $(IRB)/warnings.rb $$fl --no-inline-rbs -c --no-line-map -o "$$tmp/n.c" >/dev/null 2>&1 || { echo "inline-rbs-test: FAIL (disabled warning fixture did not compile)"; ok=0; }; \
	cmp -s "$$tmp/w.c" "$$tmp/n.c" || { echo "inline-rbs-test: FAIL (an annotation that was warned about was applied, in part or whole)"; diff "$$tmp/n.c" "$$tmp/w.c" | head -10; ok=0; }; \
	for ln in 7 12 17 22 28 34 39 45 52 55 56 59 62 64 84 87; do \
	  grep -q "warnings.rb:$$ln:[0-9:]* warning: inline RBS" "$$tmp/w.err" || { echo "inline-rbs-test: FAIL (no inline RBS warning at warnings.rb:$$ln)"; ok=0; }; done; \
	grep -q "warnings_part.rb:2:[0-9:]* warning: inline RBS" "$$tmp/w.err" || { echo "inline-rbs-test: FAIL (a warning in a required file did not name that file and line)"; ok=0; }; \
	[ "$$(grep -c 'warning: inline RBS' "$$tmp/w.err")" = 17 ] || { echo "inline-rbs-test: FAIL (expected 17 inline RBS warnings)"; cat "$$tmp/w.err"; ok=0; }; \
	if $(CC) -O0 -Ilib $$ovdef "$$tmp/w.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/w" 2>/dev/null; then \
	  "$$tmp/w" > "$$tmp/w.out" 2>"$$tmp/w.run.err"; rc=$$?; \
	  [ $$rc -eq 0 ] && [ ! -s "$$tmp/w.run.err" ] || { echo "inline-rbs-test: FAIL (warnings.rb $$fl: runtime failed)"; ok=0; }; \
	  cmp -s "$$tmp/w.out" $(IRB)/warnings.expected || { echo "inline-rbs-test: FAIL (warnings.rb output differs from CRuby)"; ok=0; }; \
	else echo "inline-rbs-test: FAIL (warnings.rb: C did not compile)"; ok=0; fi; \
	done; \
	$(call IRB_IGNORED,warnings.rb); \
	;; \
	syntax_error) \
	if $(SPINEL) $(IRB)/syntax_error.rb -c --no-line-map -o "$$tmp/s.c" >"$$tmp/s.err" 2>&1; then echo "inline-rbs-test: FAIL (a malformed signature compiled)"; ok=0; \
	else grep -q 'syntax_error.rb:3:15: inline RBS syntax error' "$$tmp/s.err" || { echo "inline-rbs-test: FAIL (a malformed signature was not reported at its line and column)"; sed -n 1,5p "$$tmp/s.err"; ok=0; }; fi; \
	;; \
	syntax_error_rbs) \
	if $(SPINEL) $(IRB)/syntax_error_rbs.rb -c --no-line-map -o "$$tmp/s.c" >"$$tmp/s.err" 2>&1; then echo "inline-rbs-test: FAIL (a malformed # @rbs line compiled)"; ok=0; \
	else grep -q 'syntax_error_rbs.rb:3:13: inline RBS syntax error' "$$tmp/s.err" || { echo "inline-rbs-test: FAIL (a malformed # @rbs line was not reported at its line and column)"; sed -n 1,5p "$$tmp/s.err"; ok=0; }; \
	grep -q 'does not start with `@rbs`' "$$tmp/s.err" && ! grep -q '`# :`' "$$tmp/s.err" || { echo "inline-rbs-test: FAIL (the hint for a malformed # @rbs line is not about # @rbs)"; sed -n 1,5p "$$tmp/s.err"; ok=0; }; fi; \
	;; \
	syntax_error_multiline) \
	if $(SPINEL) $(IRB)/syntax_error_multiline.rb -c --no-line-map -o "$$tmp/s.c" >"$$tmp/s.err" 2>&1; then echo "inline-rbs-test: FAIL (a malformed continued signature compiled)"; ok=0; \
	else grep -q 'syntax_error_multiline.rb:4:18: inline RBS syntax error' "$$tmp/s.err" || { echo "inline-rbs-test: FAIL (an error on a continuation line was not mapped to that line and column)"; sed -n 1,5p "$$tmp/s.err"; ok=0; }; fi; \
	;; \
	two_annotations) \
	if $(SPINEL) $(IRB)/two_annotations.rb -c --no-line-map -o "$$tmp/t.c" >"$$tmp/t.err" 2>&1; then echo "inline-rbs-test: FAIL (two signatures for one method compiled)"; ok=0; \
	else grep -q 'two_annotations.rb:4:.*two_annotations.rb:3' "$$tmp/t.err" || { echo "inline-rbs-test: FAIL (two signatures for one method were refused without naming both)"; sed -n 1,5p "$$tmp/t.err"; ok=0; }; fi; \
	;; \
	sclass_receiver_def) \
	$(SPINEL) $(IRB)/sclass_receiver_def.rb -c --no-line-map -o "$$tmp/srd.c" 2>"$$tmp/srd.err" || { echo "inline-rbs-test: FAIL (a malformed annotation on a def self. in class << self stopped the build)"; sed -n 1,3p "$$tmp/srd.err"; ok=0; }; \
	[ "$$(grep -c 'not applied' "$$tmp/srd.err")" = 1 ] && grep -q 'sclass_receiver_def.rb:7:' "$$tmp/srd.err" || { echo "inline-rbs-test: FAIL (class << self: the def self. annotation was not the one warning, or the receiverless def's was not applied)"; sed -n 1,3p "$$tmp/srd.err"; ok=0; }; \
	;; \
	uncalled_method) \
	$(SPINEL) $(IRB)/uncalled_method.rb -c --no-line-map -o "$$tmp/u.c" 2>"$$tmp/u.err" || { echo "inline-rbs-test: FAIL (an annotated method nothing calls stopped the build)"; sed -n 1,3p "$$tmp/u.err"; ok=0; }; \
	if grep -vq '^Wrote ' "$$tmp/u.err"; then echo "inline-rbs-test: FAIL (an annotated method nothing calls drew a diagnostic)"; sed -n 1,3p "$$tmp/u.err"; ok=0; fi; \
	if $(SPINEL) $(IRB)/uncalled_method.rb --rbs $(IRB)/sig/uncalled_method_disagree -c --no-line-map -o "$$tmp/d.c" >"$$tmp/d.err" 2>&1; then echo "inline-rbs-test: FAIL (inline RBS on a method nothing calls disagreeing with --rbs compiled)"; ok=0; \
	else grep -q 'uncalled_method.rb:7:.*names.rbs:2' "$$tmp/d.err" || { echo "inline-rbs-test: FAIL (a disagreement on a method nothing calls was refused without naming both)"; sed -n 1,5p "$$tmp/d.err"; ok=0; }; fi; \
	$(SPINEL) $(IRB)/uncalled_method_replaced.rb --rbs $(IRB)/sig/uncalled_method_disagree -c --no-line-map -o "$$tmp/r.c" 2>"$$tmp/r.err" || { echo "inline-rbs-test: FAIL (a replaced annotated method nothing calls stopped the build)"; sed -n 1,3p "$$tmp/r.err"; ok=0; }; \
	[ "$$(grep -c 'not applied' "$$tmp/r.err")" = 1 ] && grep -q 'uncalled_method_replaced.rb:5:3: .*uncalled_method_replaced.rb:8, replaces this one' "$$tmp/r.err" || { echo "inline-rbs-test: FAIL (a replaced annotated method nothing calls: the one warning did not name the replacement)"; sed -n 1,3p "$$tmp/r.err"; ok=0; }; \
	;; \
	self_types_agree) \
	$(SPINEL) $(IRB)/self_types.rb --rbs $(IRB)/sig/self_types_agree -c --no-line-map -o "$$tmp/both.c" 2>"$$tmp/both.err" || { echo "inline-rbs-test: FAIL (an inline -> self agreeing with the class the .rbs names was refused)"; sed -n 1,5p "$$tmp/both.err"; ok=0; }; \
	$(SPINEL) $(IRB)/self_types.rb -c --no-line-map -o "$$tmp/inl.c" >/dev/null 2>&1; \
	cmp -s "$$tmp/both.c" "$$tmp/inl.c" || { echo "inline-rbs-test: FAIL (-> self and the class the .rbs names compile differently from inline RBS alone)"; ok=0; }; \
	if grep -vq '^Wrote ' "$$tmp/both.err"; then echo "inline-rbs-test: FAIL (-> self and the class the .rbs names drew a diagnostic)"; sed -n 1,3p "$$tmp/both.err"; ok=0; fi; \
	;; \
	precedence_agree) \
	$(SPINEL) $(IRB)/precedence.rb --rbs $(IRB)/sig/precedence_agree -c --no-line-map -o "$$tmp/both.c" 2>"$$tmp/both.err" || { echo "inline-rbs-test: FAIL (an inline annotation agreeing with --rbs was refused)"; sed -n 1,5p "$$tmp/both.err"; ok=0; }; \
	$(SPINEL) $(IRB)/precedence.rb -c --no-line-map -o "$$tmp/inl.c" >/dev/null 2>&1; \
	cmp -s "$$tmp/both.c" "$$tmp/inl.c" || { echo "inline-rbs-test: FAIL (agreeing inline RBS and --rbs compile differently from inline RBS alone)"; ok=0; }; \
	if grep -vq '^Wrote ' "$$tmp/both.err"; then echo "inline-rbs-test: FAIL (agreeing inline RBS and --rbs drew a diagnostic)"; sed -n 1,3p "$$tmp/both.err"; ok=0; fi; \
	;; \
	precedence_disagree) \
	if $(SPINEL) $(IRB)/precedence.rb --rbs $(IRB)/sig/precedence_disagree -c --no-line-map -o "$$tmp/d.c" >"$$tmp/d.err" 2>&1; then echo "inline-rbs-test: FAIL (inline RBS disagreeing with --rbs compiled)"; ok=0; \
	else grep -q 'precedence.rb:5:.*meter.rbs:2' "$$tmp/d.err" || { echo "inline-rbs-test: FAIL (a disagreement with --rbs was refused without naming both)"; sed -n 1,5p "$$tmp/d.err"; ok=0; }; fi; \
	;; \
	precedence_module_function) \
	if $(SPINEL) $(IRB)/precedence_module_function.rb --rbs $(IRB)/sig/precedence_module_function -c --no-line-map -o "$$tmp/d.c" >"$$tmp/d.err" 2>&1; then echo "inline-rbs-test: FAIL (inline RBS on a module function disagreeing with --rbs on its includer's copy compiled)"; ok=0; \
	else grep -q 'precedence_module_function.rb:6:.*disagrees with the .rbs signature at .*gauge.rbs:2' "$$tmp/d.err" || { echo "inline-rbs-test: FAIL (a module function's disagreement with --rbs was refused without naming both)"; sed -n 1,5p "$$tmp/d.err"; ok=0; }; fi; \
	;; \
	reader_pin_precedence) \
	for fl in "" --int-overflow=promote; do \
	  ovdef=""; [ "$$fl" != --int-overflow=promote ] || ovdef=-DSP_INT_OVERFLOW_MODE_PROMOTE; \
	  for mode in inline both; do \
	    rbs=""; [ $$mode != both ] || rbs="--rbs $(IRB)/sig/reader_pin_agree"; \
	    $(SPINEL) $(IRB)/reader_pin_precedence.rb $$fl $$rbs -c --no-line-map -o "$$tmp/$$mode.c" 2>"$$tmp/$$mode.err" || { echo "inline-rbs-test: FAIL (reader_pin_precedence $$mode $$fl: the compile failed)"; cat "$$tmp/$$mode.err"; ok=0; }; \
	    if grep -vq '^Wrote ' "$$tmp/$$mode.err"; then echo "inline-rbs-test: FAIL (reader_pin_precedence $$mode $$fl: unexpected diagnostics)"; cat "$$tmp/$$mode.err"; ok=0; fi; \
	  done; \
	  cmp -s "$$tmp/inline.c" "$$tmp/both.c" || { echo "inline-rbs-test: FAIL (agreeing reader pins changed the C $$fl)"; ok=0; }; \
	  if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) $$ovdef "$$tmp/inline.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/x" 2>"$$tmp/cc.err"; then \
	    "$$tmp/x" > "$$tmp/x.out" 2>"$$tmp/x.err"; rc=$$?; \
	    [ $$rc -eq 0 ] && [ ! -s "$$tmp/x.err" ] && cmp -s "$$tmp/x.out" $(IRB)/reader_pin_precedence.expected || { echo "inline-rbs-test: FAIL (reader_pin_precedence $$fl: runtime status, stderr or output differs from CRuby)"; ok=0; }; \
	  else echo "inline-rbs-test: FAIL (reader_pin_precedence $$fl: C did not compile)"; sed -n 1,10p "$$tmp/cc.err"; ok=0; fi; \
	  if $(SPINEL) $(IRB)/reader_pin_precedence.rb $$fl --rbs $(IRB)/sig/reader_pin_disagree -c --no-line-map -o "$$tmp/d.c" >"$$tmp/d.err" 2>&1; then echo "inline-rbs-test: FAIL (conflicting external reader pins compiled $$fl)"; ok=0; fi; \
	  [ "$$(grep -c 'disagrees with the .rbs signature' "$$tmp/d.err")" = 4 ] || { echo "inline-rbs-test: FAIL (expected four external reader-pin disagreements $$fl)"; cat "$$tmp/d.err"; ok=0; }; \
	  for at in 5:2:ExplicitReader 19:6:ImplicitReader 19:7:ImplicitReader 26:11:MemoReader; do \
	    ln=$${at%%:*}; rest=$${at#*:}; rln=$${rest%%:*}; cn=$${rest#*:}; \
	    grep -q "reader_pin_precedence.rb:$$ln: inline RBS: the type of $$cn @items disagrees with the .rbs signature at .*readers.rbs:$$rln$$" "$$tmp/d.err" || { echo "inline-rbs-test: FAIL (external reader-pin disagreement omitted $$at $$fl)"; cat "$$tmp/d.err"; ok=0; }; \
	  done; \
	done; \
	;; \
	reader_pin_conflicts) \
	for fl in "" --int-overflow=promote; do \
	  if $(SPINEL) $(IRB)/reader_pin_conflicts.rb $$fl -c --no-line-map -o "$$tmp/d.c" >"$$tmp/d.err" 2>&1; then echo "inline-rbs-test: FAIL (conflicting inline reader pins compiled $$fl)"; ok=0; fi; \
	  [ "$$(grep -c 'disagrees with another annotation' "$$tmp/d.err")" = 4 ] || { echo "inline-rbs-test: FAIL (expected four inline reader-pin disagreements $$fl)"; cat "$$tmp/d.err"; ok=0; }; \
	  for at in 10:4:IvarFirst 15:18:ReaderFirst 33:30:StringsFirst 45:42:IntegersFirst; do \
	    ln=$${at%%:*}; rest=$${at#*:}; prev=$${rest%%:*}; cn=$${rest#*:}; \
	    grep -q "reader_pin_conflicts.rb:$$ln: inline RBS: the type of $$cn @items disagrees with another annotation at .*reader_pin_conflicts.rb:$$prev$$" "$$tmp/d.err" || { echo "inline-rbs-test: FAIL (inline reader-pin disagreement omitted $$at $$fl)"; cat "$$tmp/d.err"; ok=0; }; \
	  done; \
	done; \
	;; \
	stray_rb) \
	$(SPINEL) $(IRB)/precedence.rb --no-inline-rbs --rbs $(IRB)/sig/stray -c --no-line-map -o "$$tmp/s.c" >/dev/null 2>&1; \
	$(SPINEL) $(IRB)/precedence.rb --no-inline-rbs -c --no-line-map -o "$$tmp/n.c" >/dev/null 2>&1; \
	cmp -s "$$tmp/s.c" "$$tmp/n.c" || { echo "inline-rbs-test: FAIL (a .rb file under an --rbs directory contributed types)"; ok=0; }; \
	;; \
	override_family) \
	$(SPINEL) $(IRB)/override_family.rb -c --no-line-map -o "$$tmp/o.c" 2>"$$tmp/o.err" || { echo "inline-rbs-test: FAIL (override_family did not compile)"; ok=0; }; \
	grep -q 'override_family.rb:4:[0-9:]* warning: inline RBS' "$$tmp/o.err" || { echo "inline-rbs-test: FAIL (an unapplied return on an overridden method was not reported)"; sed -n 1,3p "$$tmp/o.err"; ok=0; }; \
	grep -Eq 'sp_RbVal lv_x' "$$tmp/o.c" || { echo "inline-rbs-test: FAIL (the parameter of an overridden method lost its annotation)"; ok=0; }; \
	$(SPINEL) $(IRB)/override_family.rb --no-inline-rbs --rbs $(IRB)/sig/override_family -c --no-line-map -o "$$tmp/r.c" >/dev/null 2>&1; \
	cmp -s "$$tmp/o.c" "$$tmp/r.c" || { echo "inline-rbs-test: FAIL (the warned-about return of an overridden method did more than the same .rbs signature does)"; diff "$$tmp/r.c" "$$tmp/o.c" | head -10; ok=0; }; \
	if $(CC) -O0 -Ilib "$$tmp/o.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/o" 2>/dev/null; then \
	  "$$tmp/o" > "$$tmp/o.out" 2>/dev/null; cmp -s "$$tmp/o.out" $(IRB)/override_family.expected || { echo "inline-rbs-test: FAIL (override_family output differs from CRuby)"; ok=0; }; \
	else echo "inline-rbs-test: FAIL (override_family: C did not compile)"; ok=0; fi; \
	;; \
	check_false) \
	for f in check_false check_false_builtin check_false_string_ensure; do \
	if ! $(SPINEL) $(IRB)/$$f.rb -c --no-line-map -o "$$tmp/f.c" 2>/dev/null; then \
	  echo "inline-rbs-test: FAIL ($$f: the compile failed)"; ok=0; continue; fi; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) -DSP_RBS_CHECK "$$tmp/f.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/f" 2>/dev/null; then \
	  if [ "$$f" = check_false_string_ensure ]; then \
	    "$$tmp/f" valid > "$$tmp/f.valid" 2>&1 && printf '%s\n' '"honest"' nil true | cmp -s - "$$tmp/f.valid" || { echo "inline-rbs-test: FAIL ($$f: valid String and nil returns differ)"; cat "$$tmp/f.valid"; ok=0; }; \
	  fi; \
	  if "$$tmp/f" > "$$tmp/f.out" 2>&1; then echo "inline-rbs-test: FAIL ($$f: a false inline annotation did NOT abort under -DSP_RBS_CHECK)"; ok=0; \
	  else diagnostic='seed violated'; \
	    if [ "$$f" = check_false_string_ensure ]; then diagnostic='seed violated: the return value'; fi; \
	    grep -Fq "$$diagnostic" "$$tmp/f.out" || { echo "inline-rbs-test: FAIL ($$f: a false inline annotation aborted without naming the slot)"; sed -n 1,3p "$$tmp/f.out"; ok=0; }; fi; \
	else echo "inline-rbs-test: FAIL ($$f: C did not compile)"; ok=0; fi; \
	done; \
	for h in check_honest builtin_classes; do \
	if ! $(SPINEL) $(IRB)/$$h.rb -c --no-line-map -o "$$tmp/h.c" 2>/dev/null; then \
	  echo "inline-rbs-test: FAIL ($$h: the compile failed)"; ok=0; continue; fi; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) -DSP_RBS_CHECK "$$tmp/h.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/h" 2>/dev/null; then \
	  "$$tmp/h" > "$$tmp/h.out" 2>&1; cmp -s "$$tmp/h.out" $(IRB)/$$h.expected || { echo "inline-rbs-test: FAIL ($$h: the run-time check fired on an honest inline annotation)"; ok=0; }; \
	else echo "inline-rbs-test: FAIL ($$h: C did not compile under -DSP_RBS_CHECK)"; ok=0; fi; \
	done; \
	;; \
	off_switch) \
	for t in warnings syntax_error; do \
	  $(SPINEL) $(IRB)/$$t.rb --no-inline-rbs -c --no-line-map -o "$$tmp/n.c" 2>"$$tmp/n.err" || { echo "inline-rbs-test: FAIL ($$t: disabled annotations stopped the compile)"; ok=0; }; \
	  if grep -vq '^Wrote ' "$$tmp/n.err"; then echo "inline-rbs-test: FAIL ($$t: disabled annotations produced diagnostics)"; ok=0; fi; \
	done; \
	;; \
	placements) \
	for fl in "" --int-overflow=promote; do \
	  ovdef=""; [ "$$fl" != --int-overflow=promote ] || ovdef=-DSP_INT_OVERFLOW_MODE_PROMOTE; \
	  $(SPINEL) $(IRB)/placements.rb $$fl -c --no-line-map -o "$$tmp/i.c" 2>"$$tmp/i.err" || { echo "inline-rbs-test: FAIL (placements: an unused annotation stopped the compile)"; cat "$$tmp/i.err"; ok=0; }; \
	  $(SPINEL) $(IRB)/placements.rb $$fl --no-inline-rbs -c --no-line-map -o "$$tmp/n.c" >/dev/null 2>&1 || { echo "inline-rbs-test: FAIL (placements: disabled compile failed)"; ok=0; }; \
	  cmp -s "$$tmp/i.c" "$$tmp/n.c" || { echo "inline-rbs-test: FAIL (placements: an unused annotation produced type facts)"; diff "$$tmp/n.c" "$$tmp/i.c" | head -10; ok=0; }; \
	  for ln in 3 6 12 16 19 22 30 35 38 45 50 55 60; do \
	    grep -q "placements.rb:$$ln:[0-9:]* warning: inline RBS" "$$tmp/i.err" || { echo "inline-rbs-test: FAIL (placements: no unused-annotation warning at line $$ln)"; ok=0; }; \
	  done; \
	  [ "$$(grep -c 'warning: inline RBS' "$$tmp/i.err")" = 13 ] || { echo "inline-rbs-test: FAIL (placements: expected thirteen unused-annotation warnings)"; cat "$$tmp/i.err"; ok=0; }; \
	  if grep -Evq '^Wrote |warning: inline RBS' "$$tmp/i.err"; then echo "inline-rbs-test: FAIL (placements: unexpected diagnostics)"; cat "$$tmp/i.err"; ok=0; fi; \
	  if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) $$ovdef "$$tmp/i.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/x" 2>"$$tmp/cc.err"; then \
	    "$$tmp/x" > "$$tmp/x.out" 2>"$$tmp/x.err"; rc=$$?; \
	    [ $$rc -eq 0 ] && [ ! -s "$$tmp/x.err" ] && cmp -s "$$tmp/x.out" $(IRB)/placements.expected || { echo "inline-rbs-test: FAIL (placements: runtime differs from CRuby)"; ok=0; }; \
	  else echo "inline-rbs-test: FAIL (placements: C did not compile)"; sed -n 1,10p "$$tmp/cc.err"; ok=0; fi; \
	done; \
	$(call IRB_IGNORED,placements.rb); \
	;; \
	duplicate_reopen_agree) \
	$(SPINEL) $(IRB)/$*.rb -c --no-line-map -o "$$tmp/i.c" 2>"$$tmp/i.err" || { echo "inline-rbs-test: FAIL ($*: the inline compile failed)"; cat "$$tmp/i.err"; ok=0; }; \
	if grep -vq '^Wrote ' "$$tmp/i.err"; then echo "inline-rbs-test: FAIL (agreeing reopened definitions produced diagnostics)"; cat "$$tmp/i.err"; ok=0; fi; \
	grep -q 'sp_RbVal sp_K_m(sp_K \*self, sp_RbVal lv_x)' "$$tmp/i.c" || { echo "inline-rbs-test: FAIL (the final agreeing definition lost its annotation)"; ok=0; }; \
	$(SPINEL) $(IRB)/$*.rb --no-inline-rbs -c --no-line-map -o "$$tmp/n.c" >/dev/null 2>&1; \
	if cmp -s "$$tmp/i.c" "$$tmp/n.c"; then echo "inline-rbs-test: FAIL (agreeing reopened annotations changed nothing)"; ok=0; fi; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/i.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/x" 2>"$$tmp/cc.err"; then \
	  "$$tmp/x" > "$$tmp/x.out" 2>"$$tmp/x.err"; rc=$$?; \
	  [ $$rc -eq 0 ] && [ ! -s "$$tmp/x.err" ] && cmp -s "$$tmp/x.out" $(IRB)/$*.expected || { echo "inline-rbs-test: FAIL (agreeing reopened definitions differ from CRuby)"; ok=0; }; \
	else echo "inline-rbs-test: FAIL ($*: C did not compile)"; sed -n 1,10p "$$tmp/cc.err"; ok=0; fi; \
	;; \
	duplicate_reopen_disagree|duplicate_nilable) \
	case $* in duplicate_reopen_disagree) lines="9 4" ;; duplicate_nilable) lines="10 5" ;; esac; \
	if $(SPINEL) $(IRB)/$*.rb -c --no-line-map -o "$$tmp/d.c" >"$$tmp/d.err" 2>&1; then echo "inline-rbs-test: FAIL ($*: two different signatures for one method compiled)"; ok=0; \
	else for ln in $$lines; do grep -q "$*.rb:$$ln" "$$tmp/d.err" || { echo "inline-rbs-test: FAIL ($*: the refusal does not name line $$ln)"; sed -n 1,5p "$$tmp/d.err"; ok=0; }; done; fi; \
	;; \
	precedence_objarray) \
	if $(SPINEL) $(IRB)/precedence_objarray.rb --rbs $(IRB)/sig/precedence_disagree_objarray -c --no-line-map -o "$$tmp/d.c" >"$$tmp/d.err" 2>&1; then echo "inline-rbs-test: FAIL (Array[Foo] inline and Array[Bar] in --rbs compiled)"; ok=0; \
	else grep -q 'precedence_objarray.rb:7:.*box.rbs:2' "$$tmp/d.err" || { echo "inline-rbs-test: FAIL (an array-of-class disagreement with --rbs was refused without naming both)"; sed -n 1,5p "$$tmp/d.err"; ok=0; }; fi; \
	$(SPINEL) $(IRB)/precedence_objarray.rb --rbs $(IRB)/sig/precedence_agree_objarray -c --no-line-map -o "$$tmp/both.c" 2>"$$tmp/both.err" || { echo "inline-rbs-test: FAIL (Array[Foo] inline and in --rbs was refused)"; sed -n 1,5p "$$tmp/both.err"; ok=0; }; \
	$(SPINEL) $(IRB)/precedence_objarray.rb -c --no-line-map -o "$$tmp/inl.c" 2>"$$tmp/inl.err"; \
	cmp -s "$$tmp/both.c" "$$tmp/inl.c" || { echo "inline-rbs-test: FAIL (agreeing Array[Foo] inline and in --rbs compile differently from inline alone)"; ok=0; }; \
	grep -v '^Wrote ' "$$tmp/both.err" > "$$tmp/both.e"; grep -v '^Wrote ' "$$tmp/inl.err" > "$$tmp/inl.e"; \
	cmp -s "$$tmp/both.e" "$$tmp/inl.e" || { echo "inline-rbs-test: FAIL (agreeing Array[Foo] inline and in --rbs drew a diagnostic inline alone does not)"; diff "$$tmp/inl.e" "$$tmp/both.e" | head -5; ok=0; }; \
	;; \
	duplicate_rbs_decl) \
	for mode in "" --no-inline-rbs; do \
	  if $(SPINEL) $(IRB)/duplicate_rbs_decl.rb $$mode --rbs $(IRB)/sig/duplicate_rbs_decl -c --no-line-map -o "$$tmp/d.c" >"$$tmp/d.err" 2>&1; then echo "inline-rbs-test: FAIL (two different .rbs declarations of one method compiled$${mode:+ with $$mode})"; ok=0; \
	  else grep -q 'declares Router#path twice with different signatures' "$$tmp/d.err" || { echo "inline-rbs-test: FAIL (an inline annotation changed how --rbs refuses two declarations of one method$${mode:+ with $$mode})"; sed -n 1,5p "$$tmp/d.err"; ok=0; }; fi; \
	done; \
	;; \
	redefine_unannotated|redefine_unannotated_req|redefine_define_method|redefine_class_eval|redefine_ignored) \
	case $* in redefine_unannotated) at=7; other="redefine_unannotated.rb:12" ;; redefine_unannotated_req) at=4; other="redefine_unannotated_part.rb:2" ;; \
	  redefine_define_method) at=5; other="redefine_define_method.rb:7" ;; redefine_class_eval) at=4; other="redefine_class_eval.rb:9" ;; \
	  redefine_ignored) at=6; other="redefine_ignored.rb:12" ;; esac; \
	$(SPINEL) $(IRB)/$*.rb -c --no-line-map -o "$$tmp/i.c" 2>"$$tmp/i.err" || { echo "inline-rbs-test: FAIL ($*: an annotation on a replaced definition stopped the compile)"; sed -n 1,5p "$$tmp/i.err"; ok=0; }; \
	grep -q "$*.rb:$$at:[0-9:]* warning: inline RBS: .* without an applied annotation, at [^ ]*$$other, replaces this one" "$$tmp/i.err" || { echo "inline-rbs-test: FAIL ($*: no warning at line $$at naming the definition at $$other that replaces it)"; sed -n 1,5p "$$tmp/i.err"; ok=0; }; \
	$(call IRB_IGNORED,$*.rb); \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/i.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/x" 2>/dev/null; then \
	  "$$tmp/x" > "$$tmp/x.out" 2>"$$tmp/x.err"; rc=$$?; [ $$rc -eq 0 ] || { echo "inline-rbs-test: FAIL ($* exited $$rc; CRuby exits 0)"; ok=0; }; \
	  cmp -s "$$tmp/x.out" $(IRB)/$*.expected || { echo "inline-rbs-test: FAIL ($* output differs from CRuby)"; ok=0; }; \
	else echo "inline-rbs-test: FAIL ($*: C did not compile)"; ok=0; fi; \
	;; \
	redefine_refused) \
	for mode in "" "--rbs $(IRB)/sig/redefine_refused"; do \
	  $(SPINEL) $(IRB)/redefine_refused.rb $$mode -c --no-line-map -o "$$tmp/i.c" 2>"$$tmp/i.err" || { echo "inline-rbs-test: FAIL (redefine_refused $$mode: a replaced annotation and a refused one stopped the compile)"; sed -n 1,5p "$$tmp/i.err"; ok=0; continue; }; \
	  grep -q "redefine_refused.rb:7:[0-9:]* warning: inline RBS: .* without an applied annotation, at [^ ]*redefine_refused.rb:10, replaces this one" "$$tmp/i.err" || { echo "inline-rbs-test: FAIL (redefine_refused $$mode: no warning at line 7 naming the definition at line 10 that replaces it)"; sed -n 1,5p "$$tmp/i.err"; ok=0; }; \
	  grep -q 'redefine_refused.rb:9:3: warning: inline RBS: the signature of `m` is not applied: `Wibble` names no type Spinel can pin' "$$tmp/i.err" || { echo "inline-rbs-test: FAIL (redefine_refused $$mode: the refused annotation at line 9 was not reported as written)"; sed -n 1,5p "$$tmp/i.err"; ok=0; }; \
	  $(SPINEL) $(IRB)/redefine_refused.rb $$mode --no-inline-rbs -c --no-line-map -o "$$tmp/n.c" >/dev/null 2>&1; \
	  cmp -s "$$tmp/i.c" "$$tmp/n.c" || { echo "inline-rbs-test: FAIL (redefine_refused $$mode: an annotation that was reported was applied, in part or whole)"; diff "$$tmp/n.c" "$$tmp/i.c" | head -10; ok=0; }; \
	  if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/i.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/x" 2>/dev/null; then \
	    "$$tmp/x" > "$$tmp/x.out" 2>"$$tmp/x.err"; rc=$$?; [ $$rc -eq 0 ] || { echo "inline-rbs-test: FAIL (redefine_refused $$mode exited $$rc; CRuby exits 0)"; ok=0; }; \
	    cmp -s "$$tmp/x.out" $(IRB)/redefine_refused.expected || { echo "inline-rbs-test: FAIL (redefine_refused $$mode output differs from CRuby)"; ok=0; }; \
	  else echo "inline-rbs-test: FAIL (redefine_refused $$mode: C did not compile)"; ok=0; fi; \
	done; \
	$(call IRB_IGNORED,redefine_refused.rb); \
	for fl in "" --int-overflow=promote; do tools/inline_rbs_ignored.sh $(SPINEL) $(IRB)/redefine_refused.rb --rbs sig/redefine_refused $$fl || ok=0; done; \
	;; \
	mixin_not_applied) \
	for tp in mixin_include=6:3:include mixin_extend=4:3:extend mixin_prepend=4:3:prepend mixin_truthful=4:3:include mixin_req=mixin_req_part.rb:2:3:include; do \
	  t=$${tp%%=*}; pos=$${tp#*=}; how=$${pos##*:}; pos=$${pos%:*}; case $$pos in *.rb:*) ;; *) pos=$$t.rb:$$pos ;; esac; \
	  $(SPINEL) $(IRB)/$$t.rb -c --no-line-map -o "$$tmp/i.c" 2>"$$tmp/i.err" || { echo "inline-rbs-test: FAIL ($$t: an annotation on a mixed-in module's method stopped the compile)"; sed -n 1,5p "$$tmp/i.err"; ok=0; continue; }; \
	  grep -q "$$pos: warning: inline RBS: the signature of .* is not applied: it is a method of a module mixed in with $$how," "$$tmp/i.err" || { echo "inline-rbs-test: FAIL ($$t: no warning at $$pos for a module mixed in with $$how)"; sed -n 1,5p "$$tmp/i.err"; ok=0; }; \
	  [ "$$(grep -c 'warning: inline RBS' "$$tmp/i.err")" = 1 ] || { echo "inline-rbs-test: FAIL ($$t: expected one inline RBS warning)"; cat "$$tmp/i.err"; ok=0; }; \
	  $(SPINEL) $(IRB)/$$t.rb --no-inline-rbs -c --no-line-map -o "$$tmp/n.c" >/dev/null 2>&1; \
	  cmp -s "$$tmp/i.c" "$$tmp/n.c" || { echo "inline-rbs-test: FAIL ($$t: an annotation that was reported was applied, in part or whole)"; diff "$$tmp/n.c" "$$tmp/i.c" | head -10; ok=0; }; \
	  $(call IRB_IGNORED,$$t.rb); \
	  if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/i.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/x" 2>/dev/null; then \
	    "$$tmp/x" > "$$tmp/x.out" 2>"$$tmp/x.err"; rc=$$?; [ $$rc -eq 0 ] || { echo "inline-rbs-test: FAIL ($$t exited $$rc; CRuby exits 0)"; ok=0; }; \
	    cmp -s "$$tmp/x.out" $(IRB)/$$t.expected || { echo "inline-rbs-test: FAIL ($$t output differs from CRuby)"; ok=0; }; \
	  else echo "inline-rbs-test: FAIL ($$t: C did not compile)"; ok=0; fi; \
	done; \
	$(SPINEL) $(IRB)/mixin_include.rb -c --no-line-map -o "$$tmp/i.c" 2>/dev/null; \
	$(SPINEL) $(IRB)/mixin_include.rb --no-inline-rbs --rbs $(IRB)/sig/mixin_include -c --no-line-map -o "$$tmp/r.c" 2>"$$tmp/r.err" || { echo "inline-rbs-test: FAIL (mixin_include: the --rbs compile failed)"; sed -n 1,5p "$$tmp/r.err"; ok=0; }; \
	cmp -s "$$tmp/i.c" "$$tmp/r.c" || { echo "inline-rbs-test: FAIL (mixin_include: the reported annotation and the equivalent --rbs signature produce different C)"; diff "$$tmp/r.c" "$$tmp/i.c" | head -10; ok=0; }; \
	$(SPINEL) $(IRB)/mixin_include.rb --rbs $(IRB)/sig/mixin_include -c --no-line-map -o "$$tmp/b.c" 2>/dev/null || { echo "inline-rbs-test: FAIL (mixin_include: the annotation and the --rbs signature together stopped the compile)"; ok=0; }; \
	cmp -s "$$tmp/i.c" "$$tmp/b.c" || { echo "inline-rbs-test: FAIL (mixin_include: the annotation and the --rbs signature together changed the C)"; ok=0; }; \
	if $(SPINEL) $(IRB)/mixin_controls.rb -c --no-line-map -o "$$tmp/c.c" >"$$tmp/c.err" 2>&1; then echo "inline-rbs-test: FAIL (mixin_controls: false annotations on methods no mixin copies compiled)"; ok=0; fi; \
	for ln in 35:wide 45:sup 46:cls 47:copy 48:own 49:peek 51:mine 52:solo; do \
	  grep -q "mixin_controls.rb:$${ln%%:*}: .*contradicted: parameter n of $${ln##*:} " "$$tmp/c.err" || { echo "inline-rbs-test: FAIL (mixin_controls: the annotation on $${ln##*:} was not applied and refused at line $${ln%%:*})"; ok=0; }; done; \
	if grep -q 'warning: inline RBS' "$$tmp/c.err"; then echo "inline-rbs-test: FAIL (mixin_controls: an annotation that applies was reported as not applied)"; grep 'warning: inline RBS' "$$tmp/c.err"; ok=0; fi; \
	if $(SPINEL) $(IRB)/mixin_ivar.rb -c --no-line-map -o "$$tmp/v.c" >"$$tmp/v.err" 2>&1; then echo "inline-rbs-test: FAIL (mixin_ivar: a false instance variable annotation compiled)"; ok=0; fi; \
	[ "$$(grep -c 'mixin_ivar.rb:9: inline RBS annotation contradicted: @x' "$$tmp/v.err")" = 1 ] || { echo "inline-rbs-test: FAIL (mixin_ivar: one false assignment was not reported exactly once)"; cat "$$tmp/v.err"; ok=0; }; \
	;; \
	analyzer_warnings) \
	$(SPINEL) $(IRB)/analyzer_warnings.rb -c --no-line-map -o "$$tmp/w.c" 2>"$$tmp/w.err" || { echo "inline-rbs-test: FAIL (an annotation the compiler cannot apply stopped the compile)"; sed -n 1,5p "$$tmp/w.err"; ok=0; }; \
	$(SPINEL) $(IRB)/analyzer_warnings.rb --no-inline-rbs -c --no-line-map -o "$$tmp/n.c" >/dev/null 2>&1; \
	cmp -s "$$tmp/w.c" "$$tmp/n.c" || { echo "inline-rbs-test: FAIL (an annotation the compiler reported was applied, in part or whole)"; diff "$$tmp/n.c" "$$tmp/w.c" | head -10; ok=0; }; \
	$(call IRB_IGNORED,analyzer_warnings.rb); \
	for w in 'analyzer_warnings_part.rb:3:3: warning: inline RBS: the signature of `part_count` is not applied: `Array[Set]` names no type' \
	         'analyzer_warnings.rb:9:3: warning: inline RBS: the declaration of @log is not applied: `Array[UnknownTime]` names no type' \
	         'analyzer_warnings.rb:12:24: warning: inline RBS: this type is not applied: `Regexp?` names no type' \
	         'analyzer_warnings.rb:10:3: warning: inline RBS: the declaration of @zone is not applied: `Net::HTTP` names no type' \
	         'analyzer_warnings.rb:20:3: warning: inline RBS: the signature of `at` is not applied: `Regexp` names no type' \
	         'analyzer_warnings.rb:25:3: warning: inline RBS: the signature of `size` is not applied: `Pathname` names no type' \
	         'analyzer_warnings.rb:33:1: warning: inline RBS: this instance variable declaration is not applied: it is not inside a class body'; do \
	  grep -qF "$$w" "$$tmp/w.err" || { echo "inline-rbs-test: FAIL (no warning '$$w')"; ok=0; }; done; \
	[ "$$(grep -c 'warning: inline RBS' "$$tmp/w.err")" = 7 ] || { echo "inline-rbs-test: FAIL (expected 7 inline RBS warnings)"; cat "$$tmp/w.err"; ok=0; }; \
	if grep -q 'obj_' "$$tmp/w.err"; then echo "inline-rbs-test: FAIL (a warning spelled a type as a seed tag, not as written)"; ok=0; fi; \
	if $(CC) -O0 -Ilib "$$tmp/w.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/w" 2>/dev/null; then \
	  "$$tmp/w" > "$$tmp/w.out" 2>/dev/null; cmp -s "$$tmp/w.out" $(IRB)/analyzer_warnings.expected || { echo "inline-rbs-test: FAIL (analyzer_warnings.rb output differs from CRuby)"; ok=0; }; \
	else echo "inline-rbs-test: FAIL (analyzer_warnings.rb: C did not compile)"; ok=0; fi; \
	;; \
	desugared_warnings) \
	$(SPINEL) $(IRB)/desugared_warnings.rb -c --no-line-map -o "$$tmp/w.c" 2>"$$tmp/w.err" || { echo "inline-rbs-test: FAIL (desugared_warnings: the compile failed)"; sed -n 1,5p "$$tmp/w.err"; ok=0; }; \
	$(call IRB_IGNORED,desugared_warnings.rb); \
	for w in 'desugared_warnings.rb:11:3: warning: inline RBS: the signature of `compact_blank` is not applied: `Array[T]` names no type'; do \
	  grep -qF "$$w" "$$tmp/w.err" || { echo "inline-rbs-test: FAIL (no warning '$$w')"; ok=0; }; done; \
	[ "$$(grep -c 'warning: inline RBS' "$$tmp/w.err")" = 1 ] || { echo "inline-rbs-test: FAIL (desugared_warnings: expected one warning per unapplied comment, 1)"; cat "$$tmp/w.err"; ok=0; }; \
	if grep -q '__enum_' "$$tmp/w.err"; then echo "inline-rbs-test: FAIL (desugared_warnings: a warning named a copy, not the method)"; ok=0; fi; \
	if $(CC) -O0 -Ilib "$$tmp/w.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/w" 2>/dev/null; then \
	  "$$tmp/w" > "$$tmp/w.out" 2>/dev/null; cmp -s "$$tmp/w.out" $(IRB)/desugared_warnings.expected || { echo "inline-rbs-test: FAIL (desugared_warnings.rb output differs from CRuby)"; ok=0; }; \
	else echo "inline-rbs-test: FAIL (desugared_warnings.rb: C did not compile)"; ok=0; fi; \
	;; \
	dump_ast_malformed) \
	for m in --dump-ast --emit-types --emit-rbs; do for tp in syntax_error=3:15 syntax_error_multiline=4:18; do \
	  t=$${tp%%=*}; pos=$${tp#*=}; \
	  if $(SPINEL) $(IRB)/$$t.rb $$m -o "$$tmp/m.out" >"$$tmp/m.std" 2>"$$tmp/m.err"; then echo "inline-rbs-test: FAIL ($$t.rb $$m: a malformed signature exited 0)"; ok=0; \
	  else grep -q "$$t.rb:$$pos: inline RBS syntax error" "$$tmp/m.err" || { echo "inline-rbs-test: FAIL ($$t.rb $$m: the malformed signature was not reported at $$pos)"; sed -n 1,5p "$$tmp/m.err"; ok=0; }; fi; \
	done; done; \
	;; \
	contradiction_inline) \
	if $(SPINEL) $(IRB)/contradiction_inline.rb -c --no-line-map -o "$$tmp/c.c" >"$$tmp/c.err" 2>&1; then echo "inline-rbs-test: FAIL (annotations the program contradicts compiled)"; ok=0; \
	else for at in "9:@reading is declared Integer at [^ ]*contradiction_inline.rb:6 " "13:Meter#label is declared to return Integer at [^ ]*contradiction_inline.rb:12 " \
	               "21:parameter n of scale is declared Integer at [^ ]*contradiction_inline.rb:15 "; do \
	  grep -q "contradiction_inline.rb:$${at%%:*}: inline RBS annotation contradicted: $${at#*:}" "$$tmp/c.err" || { echo "inline-rbs-test: FAIL (no contradiction at contradiction_inline.rb:$${at%%:*} reported as the annotation's)"; sed -n 1,9p "$$tmp/c.err"; ok=0; }; done; \
	  if grep -q 'seed contradicted' "$$tmp/c.err"; then echo "inline-rbs-test: FAIL (a contradicted inline annotation was reported as an --rbs seed)"; ok=0; fi; fi; \
	if $(SPINEL) $(IRB)/contradiction_inline.rb --no-inline-rbs --rbs $(IRB)/sig/contradiction_inline -c --no-line-map -o "$$tmp/r.c" >"$$tmp/r.err" 2>&1; then echo "inline-rbs-test: FAIL (the same signatures through --rbs compiled)"; ok=0; \
	else [ "$$(grep -c 'seed contradicted' "$$tmp/r.err")" = 3 ] || { echo "inline-rbs-test: FAIL (the same signatures through --rbs did not give the three --rbs contradictions)"; sed -n 1,9p "$$tmp/r.err"; ok=0; }; fi; \
	;; \
	objarray_boxed) \
	$(SPINEL) $(IRB)/objarray_boxed.rb -c --no-line-map -o "$$tmp/o.c" 2>"$$tmp/o.err" || { echo "inline-rbs-test: FAIL (objarray_boxed did not compile)"; sed -n 1,3p "$$tmp/o.err"; ok=0; }; \
	grep -q 'objarray_boxed.rb:11:[0-9:]* warning: inline RBS: the type of Box @items is not applied' "$$tmp/o.err" || { echo "inline-rbs-test: FAIL (an Array[Foo] annotation the array cannot honour was not reported at its line)"; sed -n 1,3p "$$tmp/o.err"; ok=0; }; \
	if grep -q 'warning: --rbs' "$$tmp/o.err"; then echo "inline-rbs-test: FAIL (an inline annotation was reported as --rbs)"; ok=0; fi; \
	$(call IRB_IGNORED,objarray_boxed.rb); \
	if $(CC) -O0 -Ilib "$$tmp/o.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/o" 2>/dev/null; then \
	  "$$tmp/o" > "$$tmp/o.out" 2>/dev/null; cmp -s "$$tmp/o.out" $(IRB)/objarray_boxed.expected || { echo "inline-rbs-test: FAIL (objarray_boxed output differs from CRuby)"; ok=0; }; \
	else echo "inline-rbs-test: FAIL (objarray_boxed: C did not compile)"; ok=0; fi; \
	;; \
	*) echo "inline-rbs-test: FAIL (no check named $*)"; ok=0 ;; \
	esac; } > "$$tmp/log" 2>&1; \
	cat "$$tmp/log"; rm -rf "$$tmp"; echo $$ok > $@
endif

# The .ok target is the test's stamp. Order-only $(SPINEL) keeps a
# compiler relink from invalidating every test.
# One snapshot test: compile $< with the integrated pipeline, run, diff
# against $<.expected (or CRuby), write PASS/FAIL/ERR to $@. Shared by the
# test/ rule and the per-package rules below.
# The generated C goes to a stable path derived from $@ (not the per-test
# tmpdir): the compile hash sccache computes covers the preprocessed source,
# which embeds the input path in #line directives, so a random tmpdir path
# would give every run a fresh cache key and the cache would never hit.
# The .c/.o are deleted after the link -- only the cache entry survives.
# The generated C names the external libraries its ffi_lib declarations asked
# for, as `/* SPINEL_LINK: -lfoo */` markers -- the same ones the spinel driver
# scrapes when it drives cc itself. This rule drives cc directly, so it has to
# read them too, or a package binding a system library (openssl) fails to link.
# Link what the driver would link. A TU that uses Thread carries codegen's
# /* SPINEL_USES_THREADS */ marker, and src/main.c answers it with the
# -DSP_THREADS archive plus -lpthread; the harness used to link the N=1
# cooperative archive for every test, so every threaded test ran in a
# configuration that never ships -- and a test whose main thread blocks in a
# syscall while another green thread must make progress deadlocked here and
# nowhere else. The PCH is dropped on that path: it was built without
# -DSP_THREADS and -Werror rejects the mismatch.
# `bigopt` below: -O1 beats -O0 on a typical test, because the optimizer prunes
# spinel_rt.h's 800+ unreferenced statics before codegen (see the OPT=-O1 note on
# `check`). But the cost of the passes that stay is superlinear in the size of
# ONE function, and a test's whole program is inlined into main. io_closed_stream
# has a 5373-line main: 82s at -O1 against 1.6s at -O0, with a roughly cubic
# curve through it (928 lines 0.9s, 3219 lines 15s, 4407 lines 43s). Past 2000
# generated lines that one function dominates and -O0 wins by a wide margin. The
# PCH still applies when the test was already built at that level. The binaries
# are the same speed here -- these are wide-API tests
# rather than loops, 0.023s vs 0.024s on the worst one.
#
# The result cache (tools/result_cache.sh). spinel always runs: the C it emits
# is how the harness knows whether anything changed, and most commits change
# the C of few programs (a refactor, none). When it is the same C as in a run
# that PASSED, built the same way against the same runtime, with the same
# expectations, the compile and the run are skipped and the stored PASS is
# reused. The key of one program is the hash of
#   - the generated C text and the .rb source;
#   - its .expected, .err.expected, .args and .stdin (absent counts too);
#   - the compile and link line as this recipe assembles it for THIS program
#     ($(CC), CFLAGS/OPT, the -O0 override, the overflow and thread defines,
#     the PCH flag, the archive and package objects picked, -l flags), and the
#     timeout;
#   - RESULT_CACHE_FP, computed once per run after the prerequisites are
#     built: the content of both runtime archives, every bundled package
#     object and build/spinel-timeout, every header under lib/ and
#     packages/, `$(CC) --version` and -dumpmachine, the OS and
#     architecture, LD_LIBRARY_PATH/LIBRARY_PATH, and the PCH directory and
#     the flags the PCH files are built with. The PCH files themselves are
#     not hashed: gcc writes different bytes for the same header, flags and
#     compiler on every build, so hashing them made every fresh checkout,
#     and every rebuild of the PCH, start with an empty cache. What a PCH
#     holds is a function of those inputs, which the key already has;
#   - RESULT_CACHE_HARNESS: bump it when this recipe's logic changes how a
#     result is decided.
# Only PASS is stored, never a failure, so a cached result can only repeat a
# pass that this exact binary, run against these exact expectations, earned.
# What a hit assumes:
#   - spinel affects the outcome only through the C it writes (the C is
#     hashed, not the compiler binary, which is the point);
#   - the binary is a function of the key: the same C, headers, PCH, archives,
#     objects, flags and compiler give the same program. libc, the system
#     libraries a test links (-lssl, -lffi) and the kernel are out of scope;
#   - the run is a function of the binary and its inputs. That does not hold
#     for a program that reads the clock, the environment, the random source,
#     files (a fixture a commit edits leaves the C alone), the network, other
#     processes or threads' timing, or the GC's counters, so such a program is
#     never cached: tools/result_cache.sh's `nocache` scans the test and every
#     local file it requires for those identifiers, and `# spinel: no-cache` in
#     a test opts out anything the scan does not see. A test without
#     .expected compares against CRuby's run and is never cached either.
# A reused pass leaves <test>.ok.cached beside the .ok, so
# `ls build/test-results/*.cached | wc -l` counts what was skipped.
# GATE_CACHE=0 (or `make gate-full`) runs everything. The entries live in
# build/result-cache, one file per key written by rename, so concurrent runs
# and configurations (CC=clang, -m32, OPT) share it safely; entries unused for
# two weeks are pruned when the test results are cleared.
GATE_CACHE ?= 1
export GATE_CACHE
RESULT_CACHE_HARNESS := 2
RESULT_CACHE_FP = $(if $(filter 0,$(GATE_CACHE)),off,$(eval RESULT_CACHE_FP := $(shell RC_CC="$(CC)" tools/result_cache.sh fp $(SP_RT_LIB) $(SP_RT_MT_LIB) $(BUNDLED_NATIVE_OBJS) $(BUNDLED_NATIVE_MT_OBJS) $(SPINEL_TIMEOUT) -- pch $(PCH_ROOT) $(PCH_FLAGS)))$(RESULT_CACHE_FP))
# A `<test>.rb.opt` file beside a test names the C optimization flag it is
# compiled with (`-O0`), for a test whose C is a shape the optimizer does not
# finish: test/cmethod_chain_reachability.rb's 24-deep static-inline chain,
# which clang's inliner expands in full once the checked arithmetic lost the
# sentinel test that kept each frame from inlining (the test checks the
# reachability walk, not the C). The same PCH compatibility check covers both overrides.
# TEST_PLAN_CHECK=--plan-check (the gate's corpus leg sets it): the compile
# that writes each test's C also reports the call decisions --plan-check
# compares, into <test>.plan beside the result. The flag adds report lines
# only (the C is the same with and without it, so the result cache still
# matches), and tools/plan_check.sh --from-results reads the reports instead
# of compiling the corpus a second time.
# A response file can carry flags whose values change at the same path. The
# single-invocation driver can also see frontend flags among the link inputs.
# Use the textual header when those inputs could change its meaning.
# TEST_LD=lld selects LLD for the generated test executables on Linux.
# Keep the driver default for normal runs and pass the selector only at link.
TEST_LDFLAGS = $(LDFLAGS)$(if $(TEST_LD), -fuse-ld=$(TEST_LD))
define RUN_ONE_TEST
@mkdir -p $(TEST_RESULT_DIR)
@# Raise the descriptor soft limit toward the hard one, best effort. A test
@# that has to reach a descriptor past FD_SETSIZE (io_select_high_fd, #4314)
@# cannot get there under a 1024 soft limit, and a shell that refuses the
@# raise leaves the test to fall back to whatever it can open.
@ulimit -n 4096 2>/dev/null || true; \
tmpdir=$$(mktemp -d /tmp/spinel-test.XXXXXX); \
ast=$$tmpdir/test.ast; \
ir=$$tmpdir/test.ir; \
cfile=$(@:.ok=.c); \
bin=$$tmpdir/test_bin; \
exp=$$tmpdir/expected; \
act=$$tmpdir/actual; \
experr=$$tmpdir/experr; \
acterr=$$tmpdir/acterr; \
args=""; \
if [ -f "$<.args" ]; then args=$$(cat "$<.args"); fi; \
stdinf=/dev/null; \
if [ -f "$<.stdin" ]; then stdinf="$<.stdin"; fi; \
rm -f "$@.diff" "$@.cached" "$@.plan" "$@.err"; \
ckey=""; hit=0; own=0; \
{ $(SPINEL) "$<" $(SP_OV_FLAG) $(TEST_PLAN_CHECK) -c --no-line-map -o "$$cfile" 2>"$$tmpdir/sperr"; sprc=$$?; \
  if [ -n "$(TEST_PLAN_CHECK)" ]; then { grep "^plan-check:" "$$tmpdir/sperr" | sed "s|^|$<: |"; \
    [ "$$sprc" -eq 0 ] || echo "$<: plan-check-exit: $$sprc"; } > "$@.plan"; fi; \
  [ "$$sprc" -eq 0 ]; } && \
perl tools/test_c_metadata.pl < "$$cfile" > "$$tmpdir/cmeta" && \
{ read -r pch_variant large threaded cext nogc && \
  IFS= read -r xlibs && IFS= read -r xobjs; } < "$$tmpdir/cmeta" && \
{ pchdir="$(PCH_ROOT)/$$pch_variant"; \
  pchuse=""; if [ "$$pch_variant" != textual ] && [ -f "$$pchdir/spinel_rt.h.gch" ]; then pchuse="$(PCH_USE)"; fi; \
  keep=""; for o in $$xobjs; do case " $(BUNDLED_NATIVE_OBJS) " in *" $$o "*) ;; *) keep="$$keep $$o";; esac; done; xobjs="$$keep"; \
  bigopt=""; \
  if [ "$$large" = 1 ]; then bigopt="-O0"; fi; \
  if [ -f "$<.opt" ]; then bigopt=$$(cat "$<.opt"); fi; \
  if [ -n "$$bigopt" ] && [ "$$bigopt" != "$(TEST_PCH_OPT)" ]; then pchuse=""; fi; \
  mtdef=""; rtlib="$(SP_RT_LIB)"; natobjs="$(BUNDLED_NATIVE_OBJS)"; mtld=""; \
  if [ "$$threaded" = 1 ]; then \
    mtdef="$(MT_DEF)"; rtlib="$(SP_RT_MT_LIB)"; natobjs="$(BUNDLED_NATIVE_MT_OBJS)"; mtld="-lpthread"; pchuse=""; \
    mtobjs=""; for o in $$xobjs; do m="$${o%.a}_mt.a"; [ -f "$$m" ] && o="$$m"; mtobjs="$$mtobjs $$o"; done; xobjs="$$mtobjs"; \
  fi; \
  cextinc=""; \
  if [ "$$cext" = 1 ]; then \
    rtlib=$$(echo "$$rtlib" | sed 's|libspinel_rt|libspinel_cext_rt|'); pchuse=""; cextinc="-Iinclude"; \
  elif [ "$$nogc" = 1 ]; then \
    rtlib=$$(echo "$$rtlib" | sed 's|\.a$$|_nogc.a|'); pchuse=""; \
  fi; \
  xlibs="$$xobjs $$xlibs"; \
  cacheable=1; \
  if [ -z "$(TEST_PCH_KEY)" ]; then pchuse=""; cacheable=0; fi; \
  for arg in $$bigopt; do \
    case "$$arg" in $(TEST_LOCAL_CFLAGS)) ;; *) pchuse=""; cacheable=0;; esac; \
  done; \
  for arg in $(TEST_LDFLAGS) $$xlibs $(GC_FLAGS); do \
    case "$$arg" in \
      $(TEST_INDIRECT_OPTS)) pchuse=""; cacheable=0;; \
      -Wl,-rpath,@loader_path|-Wl,-rpath,@loader_path/*|-Wl,-rpath,@executable_path|-Wl,-rpath,@executable_path/*) \
        case "$$arg" in \
          -Wl,-rpath,@*,*) cacheable=0;; \
          *) [ "$(TEST_HOST_OS)" = Darwin ] || cacheable=0;; \
        esac;; \
      -l:*|-l*/*) cacheable=0;; \
      -l?*|-L?*|-fuse-ld=bfd|-fuse-ld=gold|-fuse-ld=lld|-fuse-ld=mold) ;; \
      -static) [ -z "$(TEST_SINGLE_INVOKE)" ] || pchuse="";; \
      -Wl,-dead_strip|-Wl,--gc-sections|-Wl,--no-gc-sections|-Wl,--as-needed|-Wl,--no-as-needed|-Wl,--stack,8388608) ;; \
      -Wl,*) cacheable=0;; \
      *) cacheable=0; [ -z "$(TEST_SINGLE_INVOKE)" ] || pchuse="";; \
    esac; \
  done; \
  if [ $$cacheable = 1 ] && [ -f "$<.expected" ]; then \
    ckey=$$(RC_CC="$(CC)" tools/result_cache.sh key "$<" "$$cfile" \
      "$(RESULT_CACHE_FP)|$(RESULT_CACHE_HARNESS)|$(CC)|$(TEST_SINGLE_INVOKE)|$(CFLAGS) $$bigopt $(SP_OV_DEFINE) $$mtdef -Werror $(TEST_WARN_SUPPRESS) $(SEC_FLAGS) $$pchuse -Ilib|$$natobjs $$rtlib $(TEST_LDFLAGS) $(PLATFORM_LIBS) -lm $$mtld $$xlibs $(GC_FLAGS)|$(TIMEOUT10)" \
      "$<.expected" "$<.err.expected" "$<.args" "$<.stdin"); \
    if [ -n "$$ckey" ]; then \
      if tools/result_cache.sh get "$$ckey" 2>/dev/null | grep -qx PASS; then hit=1; \
      elif tools/result_cache.sh claim "$$ckey"; then own=1; \
      elif tools/result_cache.sh await "$$ckey" 2>/dev/null | grep -qx PASS; then hit=1; fi; \
    fi; \
  fi; \
  if [ $$hit = 1 ]; then \
    :; \
  elif [ -n "$(TEST_SINGLE_INVOKE)" ]; then \
    $(CC) $(CFLAGS) $$bigopt $(SP_OV_DEFINE) $$mtdef -Werror $(TEST_WARN_SUPPRESS) $(SEC_FLAGS) $$pchuse -Ilib $$cextinc "$$cfile" $$natobjs $$rtlib $(TEST_LDFLAGS) $(PLATFORM_LIBS) -lm $$mtld $$xlibs $(GC_FLAGS) -o "$$bin" 2>>"$$tmpdir/ccerr"; \
  else \
    $(CC) $(CFLAGS) $$bigopt $(SP_OV_DEFINE) $$mtdef -Werror $(TEST_WARN_SUPPRESS) $(SEC_FLAGS) $$pchuse -Ilib $$cextinc -c "$$cfile" -o "$$cfile.o" 2>>"$$tmpdir/ccerr" && \
    $(CC) $(CFLAGS) "$$cfile.o" $$natobjs $$rtlib $(TEST_LDFLAGS) $(PLATFORM_LIBS) -lm $$mtld $$xlibs $(GC_FLAGS) -o "$$bin" 2>>"$$tmpdir/ccerr"; \
  fi; }; \
built=$$?; \
if [ $$built -eq 0 ] && [ $$hit = 1 ]; then \
  echo PASS > "$@"; : > "$@.cached"; \
  if [ -t 1 ]; then printf .; fi; \
elif [ $$built -eq 0 ]; then \
  if [ -f "$<.expected" ]; then \
    LC_ALL=C sed 's/\r$$//' "$<.expected" >"$$exp.n"; \
  else \
    $(TIMEOUT10) $(REF_RUBY) "$<" $$args <"$$stdinf" >"$$exp" 2>/dev/null; \
    ruby_rc=$$?; \
    if [ $$ruby_rc -ne 0 ] && [ "$(REF_RUBY)" != "ruby" ]; then \
      $(TIMEOUT10) ruby "$<" $$args <"$$stdinf" >"$$exp" 2>/dev/null; \
    fi; \
    LC_ALL=C sed 's/\r$$//' "$$exp" >"$$exp.n"; \
  fi; \
  $(TIMEOUT10) "$$bin" $$args <"$$stdinf" >"$$act" 2>"$$acterr"; run_rc=$$?; \
  LC_ALL=C sed 's/\r$$//' "$$act" >"$$act.n"; \
  LC_ALL=C sed 's/\r$$//' "$$acterr" >"$$acterr.n"; \
  if [ -f "$<.err.expected" ]; then \
    LC_ALL=C sed 's/\r$$//' "$<.err.expected" >"$$experr.n"; \
  else \
    : > "$$experr.n"; \
  fi; \
  if cmp -s "$$exp.n" "$$act.n" && cmp -s "$$experr.n" "$$acterr.n" && [ "$$run_rc" -lt 129 ]; then \
    echo PASS > "$@"; \
    if [ -n "$$ckey" ]; then echo PASS | tools/result_cache.sh put "$$ckey"; fi; \
    if [ -t 1 ]; then printf .; fi; \
  else \
    echo FAIL > "$@"; \
    { if [ "$$run_rc" -eq 124 ]; then echo "=== timed out: 10 s of CPU, or the clock backstop of 60 s (the output below is partial) ==="; fi; \
      if [ "$$run_rc" -ge 129 ]; then echo "=== killed by signal $$((run_rc - 128)) (a program that dies by a signal fails, whatever it printed) ==="; fi; \
      echo "=== stdout diff (expected vs actual) ==="; diff -u "$$exp.n" "$$act.n" || true; \
      echo "=== stderr diff (expected vs actual) ==="; diff -u "$$experr.n" "$$acterr.n" || true; } > "$@.diff" 2>&1; \
    if [ -t 1 ]; then printf F; fi; \
  fi; \
else \
  echo ERR > "$@"; \
  cat "$$tmpdir/sperr" "$$tmpdir/ccerr" > "$@.err" 2>/dev/null; \
  if [ -t 1 ]; then printf E; fi; \
fi; \
if [ $$own = 1 ]; then tools/result_cache.sh release "$$ckey"; fi; \
rm -f "$$cfile" "$$cfile.o"; \
rm -rf "$$tmpdir"
endef

# Per-package test rules (one pattern rule per bundled package: GNU Make
# patterns allow a single %, so the package name is fixed per rule).
define PKG_TEST_RULE
$(TEST_RESULT_DIR)/pkg.$(1).%.ok: packages/$(1)/test/%.rb $$(SP_RT_LIB) $$(SP_RT_MT_LIB) $$(BUNDLED_NATIVE_OBJS) $$(BUNDLED_NATIVE_MT_OBJS) $$(BUNDLED_CEXT_STAMPS) $$(TEST_PCHS) | $$(SPINEL) $$(SPINEL_TIMEOUT)
	$$(RUN_ONE_TEST)
endef
$(foreach d,$(wildcard packages/*/test),$(eval $(call PKG_TEST_RULE,$(patsubst packages/%/test,%,$(d)))))

$(TEST_RESULT_DIR)/%.ok: test/%.rb $(SP_RT_LIB) $(SP_RT_MT_LIB) $(SP_RT_NOGC_LIB) $(SP_RT_MT_NOGC_LIB) $(BUNDLED_NATIVE_OBJS) $(BUNDLED_NATIVE_MT_OBJS) $(TEST_PCHS) | $(SPINEL) $(SPINEL_TIMEOUT)
	$(RUN_ONE_TEST)

clean-test-results:
	@rm -rf $(TEST_RESULT_DIR)
	@tools/result_cache.sh prune

# ---- Expected-output regeneration ----
# Snapshot each test's reference Ruby output so the test target uses the file
# directly and skips per-test ruby. .expected is stdout; .err.expected is stderr
# and is refreshed only where it already exists (a missing one means "stderr
# must be empty" and is left untouched).
EXPECTED_FILES     := $(patsubst test/%.rb,test/%.rb.expected,$(TESTS))
ERR_EXPECTED_FILES := $(wildcard test/*.rb.err.expected)

regen-expected: $(EXPECTED_FILES)
# Separate from regen-expected so a routine stdout refresh never rewrites the
# stderr sidecars (e.g. while a developer is using stderr for debugging).
regen-expected-err: $(ERR_EXPECTED_FILES)

# Benchmark snapshots: `make bench` uses benchmark/<name>.rb.expected when it
# exists and only falls back to running CRuby without one. The oracle runs
# here, once, instead of on every bench invocation -- the CRuby leg was ~2/3
# of bench wall time (bm_range_each alone spends ~25s in CRuby).
BENCH_EXPECTED_FILES := $(patsubst %.rb,%.rb.expected,$(wildcard benchmark/*.rb))
regen-bench-expected: $(BENCH_EXPECTED_FILES)
# Not regen-snapshot: benches need the 60s oracle budget (bm_range_each runs
# ~25s under CRuby), not the 10s test budget.
benchmark/%.rb.expected: benchmark/%.rb | $(SPINEL_TIMEOUT)
	@rc=0; $(TIMEOUT60) $(REF_RUBY) $< >$@.tmp 2>/dev/null || rc=$$?; \
	if [ $$rc -ne 0 ] && [ "$(REF_RUBY)" != "ruby" ]; then \
	  rc=0; $(TIMEOUT60) ruby $< >$@.tmp 2>/dev/null || rc=$$?; \
	fi; \
	if [ $$rc -ne 0 ]; then \
	  echo "regen-bench-expected: $< failed (rc=$$rc); skipping $@" >&2; rm -f $@.tmp; \
	else \
	  LC_ALL=C sed 's/\r$$//' $@.tmp > $@; rm -f $@.tmp; echo "regen $@"; \
	fi

# Regenerate $@ from the reference Ruby (falling back to a system ruby); $1 is
# the redirection selecting which stream to capture into $@.tmp. A failing
# oracle is skipped so a stale snapshot is kept rather than clobbered.
define regen-snapshot
@args=""; \
if [ -f "$<.args" ]; then args=$$(cat "$<.args"); fi; \
stdinf=/dev/null; \
if [ -f "$<.stdin" ]; then stdinf="$<.stdin"; fi; \
rc=0; $(TIMEOUT10) $(REF_RUBY) $< $$args <"$$stdinf" $1 || rc=$$?; \
if [ $$rc -ne 0 ] && [ "$(REF_RUBY)" != "ruby" ]; then \
  rc=0; $(TIMEOUT10) ruby $< $$args <"$$stdinf" $1 || rc=$$?; \
fi; \
if [ $$rc -ne 0 ]; then \
  echo "regen-expected: $< failed (rc=$$rc); skipping $@" >&2; rm -f $@.tmp; \
else \
  LC_ALL=C sed 's/\r$$//' $@.tmp > $@; rm -f $@.tmp; \
fi
endef

test/%.rb.expected: test/%.rb
	$(call regen-snapshot,>$@.tmp 2>/dev/null)

test/%.rb.err.expected: test/%.rb
	$(call regen-snapshot,2>$@.tmp >/dev/null)

# Each benchmark is independent: compile it, run it, diff against CRuby (or its
# .expected), and drop a one-word verdict file. Both processes must succeed;
# matching partial output does not make a failed execution pass. `xargs -P`
# runs them across the cores (serial under a jobserver -- see BENCH_PJOBS).
# Scratch paths are keyed by
# the benchmark's basename: unique per benchmark (so parallel workers never
# collide) AND stable across runs, so the generated C's embedded __FILE__ stays
# constant and the cc (ccache) cache keeps hitting -- a per-run mktemp path would
# defeat it. Verdicts are aggregated in benchmark order (deterministic).
# Compile-time scaling (#4847): spinel's analysis and C emission on the
# synthetic program of tools/compile_scale_gen.rb at two sizes, with the growth
# between them. Read the ratio, not the seconds (the program is linear in K).
# `ruby tools/compile_scale.rb --cc --check K...` also builds and checks.
BENCH_COMPILE_K ?= 100 200
.PHONY: bench-compile
bench-compile: $(SPINEL)
	@ruby tools/compile_scale.rb $(BENCH_COMPILE_K)

# What an RBS signature buys on one hot path (docs/inline-rbs.md): the loop of
# benchmark/bm_rbs_items.rb built without RBS, with its inline annotation and
# with the same signature through --rbs, beside a control inference already
# types; the call's dispatch in the C, binary and .text sizes, interleaved
# timings and CRuby parity. A measurement, not part of the gate.
# BENCH_RBS_ARGS="--runs 11 --n 200000000" sets the repetitions and the size.
BENCH_RBS_ARGS ?=
.PHONY: bench-rbs
bench-rbs: $(SPINEL) $(SP_RT_LIB) rbs-seed-extractor
	@ruby tools/rbs_bench.rb $(BENCH_RBS_ARGS)

bench: $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB) $(SPINEL_TIMEOUT)
	@if [ -z "$(TIMEOUT_BIN)" ]; then echo "Note: no 'timeout' command found; running without time limits."; fi
	@rm -rf build/bench-results; mkdir -p build/bench-results
	@ls benchmark/*.rb | xargs -P $(BENCH_PJOBS) -n 1 sh -c '\
	  f="$$1"; bn=$$(basename "$$f" .rb); d=build/bench-results; res="$$d/$$bn.res"; \
	  c="$$d/$$bn.c"; o="$$d/$$bn.o"; bin="$$d/$$bn.bin"; exp="$$d/$$bn.exp"; act="$$d/$$bn.act"; \
	  mtdef=""; rtlib="$(SP_RT_LIB)"; natobjs="$(BUNDLED_NATIVE_OBJS)"; mtld=""; \
	  if $(TIMEOUT10) $(SPINEL) "$$f" -c --no-line-map -o "$$c" 2>/dev/null; then \
	    if grep -q SPINEL_USES_THREADS "$$c"; then \
	      mtdef="$(MT_DEF)"; rtlib="$(SP_RT_MT_LIB)"; natobjs="$(BUNDLED_NATIVE_MT_OBJS)"; mtld="-lpthread"; \
	    fi; \
	  fi; \
	  if [ -f "$$c" ] \
	     && $(CC) $(CFLAGS) $$mtdef -Werror $(TEST_WARN_SUPPRESS) $(SEC_FLAGS) -Ilib -c "$$c" -o "$$o" 2>/dev/null \
	     && $(CC) $(CFLAGS) "$$o" $$natobjs $$rtlib $(LDFLAGS) $(PLATFORM_LIBS) -lm $$mtld $(GC_FLAGS) -o "$$bin" 2>/dev/null; then \
	    if [ -f "$$f.expected" ]; then cp "$$f.expected" "$$exp" 2>"$$exp.err"; rc=$$?; \
	    else $(TIMEOUT60) $(REF_RUBY) "$$f" >"$$exp" 2>"$$exp.err"; rc=$$?; \
	      if [ $$rc -ne 0 ] && [ "$(REF_RUBY)" != "ruby" ]; then $(TIMEOUT60) ruby "$$f" >"$$exp" 2>"$$exp.err"; rc=$$?; fi; \
	    fi; \
	    if [ $$rc -eq 124 ]; then echo SKIP >"$$res"; \
	    else $(TIMEOUT60) "$$bin" >"$$act" 2>"$$act.err"; run_rc=$$?; \
	      LC_ALL=C sed "s/\r$$//" "$$exp" >"$$exp.n"; LC_ALL=C sed "s/\r$$//" "$$act" >"$$act.n"; \
	      if [ $$rc -eq 0 ] && [ $$run_rc -eq 0 ] && cmp -s "$$exp.n" "$$act.n"; then echo PASS >"$$res"; \
	      else { echo FAIL; \
	        if [ $$rc -ne 0 ]; then echo "Reference exit status: $$rc"; head -10 "$$exp.err"; fi; \
	        if [ $$run_rc -ne 0 ]; then echo "Spinel exit status: $$run_rc"; head -10 "$$act.err"; fi; \
	        diff -u "$$exp.n" "$$act.n" 2>&1 | head -40; } >"$$res"; fi; \
	    fi; \
	  else echo ERR >"$$res"; fi' sh
	@pass=0; fail=0; err=0; skip=0; \
	for r in build/bench-results/*.res; do \
	  [ -e "$$r" ] || continue; \
	  bn=$$(basename "$$r" .res); s=$$(head -1 "$$r"); \
	  case "$$s" in \
	    PASS) pass=$$((pass+1));; \
	    SKIP) echo "SKIP: $$bn (ruby timeout)"; skip=$$((skip+1));; \
	    FAIL) echo "FAIL: $$bn"; tail -n +2 "$$r" | head -40; fail=$$((fail+1));; \
	    *) echo "ERR:  $$bn"; err=$$((err+1));; \
	  esac; \
	done; \
	rm -rf build/bench-results; \
	echo "Benchmarks: $$pass pass, $$fail fail, $$err error, $$skip skip"; \
	if [ $$fail -ne 0 ] || [ $$err -ne 0 ]; then exit 1; fi

# ---- ruby/spec coverage harness (tools/rubyspec/) ----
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
rubyspec-gate: $(SPINEL) $(RUBYSPEC_DIR)/.pinned | $(SPINEL_TIMEOUT)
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
	  if ! RUBYSPEC_ONLY=build/rubyspec-gate-$$nm.list RUBYSPEC_GATE=1 \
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

optcarrot: $(SPINEL) $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@if [ -z "$(OPTCARROT_INT_OVERFLOW_DEFINE)" ]; then \
	  echo "optcarrot: OPTCARROT_INT_OVERFLOW must be raise, wrap or promote, not '$(OPTCARROT_INT_OVERFLOW)'" >&2; exit 1; \
	fi
	@if [ ! -d $(OPTCARROT_DIR) ]; then \
	  git clone --depth=1 --branch=$(OPTCARROT_BRANCH) $(OPTCARROT_REPO) $(OPTCARROT_DIR); \
	fi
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
	@if [ ! -d $(RUBYBOY_DIR) ]; then \
	  git clone --depth=1 --branch=$(RUBYBOY_TAG) $(RUBYBOY_REPO) $(RUBYBOY_DIR); \
	fi
	@$(SPINEL) -I $(RUBYBOY_DIR)/lib $(RUBYBOY_DIR)/exe/rubyboy-bench -o build/rubyboy-bench
	@out=$$($(TIMEOUT60) ./build/rubyboy-bench --frames 600 --count 3 2>&1); \
	echo "$$out"; \
	if echo "$$out" | grep -q "^Checksum: $(RUBYBOY_CHECKSUM)$$"; then \
	  echo "Rubyboy: OK"; \
	else \
	  echo "Rubyboy: FAIL -- expected 'Checksum: $(RUBYBOY_CHECKSUM)'"; \
	  exit 1; \
	fi

# ---- Developer gates ----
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
# Every fixture is also BUILT and RUN first. TESTS is `test/*.rb`, which does
# not reach this directory, and the assertions below read the emitted C as text
# only -- so without this a fixture whose C names the right types but does not
# compile, or compiles and then raises, passes the whole leg.
# The C a String parameter, field or local is declared as, which the checks
# below read: the handle (a handle needs no cell)
STR_SLOT_C = sp_String \*
STR_SLOT_RE = sp_String[[:space:]]*\*
STR_BYREF_S = sp_String \* lv_s
STR_BYREF_PLAIN = sp_String \* lv_plain
# (two recipes: one shell command holds at most 128KB, and the checks outgrew it)
.PHONY: infer-test-1 infer-test-2
infer-test: infer-test-1 infer-test-2
infer-test-1: $(SPINEL) $(SP_RT_LIB)
	@tmp=$$(mktemp -d /tmp/spinel-infer.XXXXXX); ok=1; \
	for f in test/infer/*.rb; do \
	  $(SPINEL) "$$f" -o "$$tmp/ibin" >/dev/null 2>&1 || { echo "infer-test: FAIL ($$f: the emitted C does not compile)"; ok=0; continue; }; \
	  "$$tmp/ibin" >/dev/null 2>&1 || { echo "infer-test: FAIL ($$f: the program does not run)"; ok=0; }; \
	done; \
	if [ -f "$(RBS_INC)/rbs/parser.h" ]; then \
	$(SPINEL) test/getter_pending_receiver.rb -c --no-line-map -o "$$tmp/gpr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (getter_pending_receiver: -c)"; ok=0; }; \
	for cls in Response Entry; do \
	  awk "/^struct sp_$${cls}_s \\{/,/^\\}/" "$$tmp/gpr.c" | grep -Fq 'sp_StrStrHash * iv_headers;' || { echo "infer-test: FAIL (a pending getter receiver widened $$cls headers)"; ok=0; }; \
	done; \
	else echo "infer-test: getter_pending_receiver skipped (no rbs parser)"; fi; \
	$(SPINEL) test/getter_pending_receiver_fallback.rb -c --no-line-map -o "$$tmp/gpf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (getter_pending_receiver_fallback: -c)"; ok=0; }; \
	awk '/^struct sp_Ring_s \{/,/^\}/' "$$tmp/gpf.c" | grep -Fq 'sp_PolyPolyHash * iv_data;' || { echo "infer-test: FAIL (an unknown getter receiver lost its conservative write)"; ok=0; }; \
	$(SPINEL) test/getter_boxed_receiver_owners.rb -c --no-line-map -o "$$tmp/gbo.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (getter_boxed_receiver_owners: -c)"; ok=0; }; \
	awk '/^struct sp_Left_s \{/,/^\}/' "$$tmp/gbo.c" | grep -Fq 'sp_PolyPolyHash * iv_letters;' && awk '/^struct sp_Right_s \{/,/^\}/' "$$tmp/gbo.c" | grep -Fq 'sp_PolyPolyHash * iv_numbers;' || { echo "infer-test: FAIL (a boxed getter receiver lost a possible owner)"; ok=0; }; \
	$(SPINEL) test/obj_array_reduce_narrows.rb -c --no-line-map -o "$$tmp/oar.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile obj_array_reduce_narrows)"; exit 1; }; \
	awk '/^struct sp_Bin_s \{/,/^\}/' "$$tmp/oar.c" | grep -Fq 'sp_PtrArray * iv_cells;' || { echo "infer-test: FAIL (a reduce or an inject over an Array of one class kept it boxed)"; ok=0; }; \
	$(SPINEL) test/ivar_never_set_reads_nil.rb -c --no-line-map -o "$$tmp/insn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ivar_never_set_reads_nil: -c)"; ok=0; }; \
	awk '/^struct sp_Board_s \{/,/^\}/' "$$tmp/insn.c" | grep -Fq 'sp_int iv_size;' && grep -q '^static void sp_Game_initialize(sp_Game \*self, sp_oint lv_size' "$$tmp/insn.c" && grep -q 'sp_int sp_Game_limit(sp_Game \*self)' "$$tmp/insn.c" || { echo "infer-test: FAIL (an ivar nothing sets read untyped and boxed what it reached)"; ok=0; }; \
	$(SPINEL) test/infer/object_array_unnamed_method.rb -c --no-line-map -o "$$tmp/oau.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile object_array_unnamed_method)"; exit 1; }; \
	awk '/^struct sp_Store_s \{/,/^\}/' "$$tmp/oau.c" | grep -Fq 'sp_PtrArray * iv_items;' || { echo "infer-test: FAIL (a select a method nothing names answers kept an Array of one class boxed)"; ok=0; }; \
	$(SPINEL) test/infer/object_array_dead_dynamic_read.rb -c --no-line-map -o "$$tmp/oad.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile object_array_dead_dynamic_read)"; ok=0; }; \
	awk '/^struct sp_Store_s \{/,/^\}/' "$$tmp/oad.c" | grep -Fq 'sp_PtrArray * iv_items;' || { echo "infer-test: FAIL (a reader a method nothing names calls on an untyped receiver kept an Array of one class boxed)"; ok=0; }; \
	$(SPINEL) test/is_a_user_class_guard_narrows.rb -c --no-line-map -o "$$tmp/iug.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (is_a_user_class_guard_narrows: -c)"; ok=0; }; \
	grep -q 'sp_Int_tag((sp_Int \*)(sp_Int \*)sp_poly_unbox_cls(lv_x' "$$tmp/iug.c" || { echo "infer-test: FAIL (is_a?(Int) left a guarded call on a user class in boxed dispatch)"; ok=0; }; \
	$(SPINEL) test/obj_array_zip_narrows.rb -c --no-line-map -o "$$tmp/oaz.c" >/dev/null 2>"$$tmp/oaz.err" || { echo "infer-test: FAIL (compile obj_array_zip_narrows)"; exit 1; }; \
	! grep -q 'did not converge' "$$tmp/oaz.err" || { echo "infer-test: FAIL (a zip's first parameter, pinned to its receiver's element class while the receiver still read boxed, was widened and pinned again every round: the fixpoint ran to its cap)"; ok=0; }; \
	[ "$$(awk '/^struct sp_Layer_s \{/,/^\}/' "$$tmp/oaz.c" | grep -c 'sp_PtrArray \* iv_')" = 2 ] || { echo "infer-test: FAIL (a zip over an Array of one class, as receiver or operand, kept it boxed)"; ok=0; }; \
	$(SPINEL) test/object_method_ivar_receivers.rb -c --no-line-map -o "$$tmp/oir.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (object_method_ivar_receivers: -c)"; ok=0; }; \
	grep -q 'static sp_PointValue sp_PointValue_new(' "$$tmp/oir.c" && ! grep -q 'iv_unused;' "$$tmp/oir.c" || { echo "infer-test: FAIL (an Object setter changes unrelated layouts)"; ok=0; }; \
	$(SPINEL) test/string_unpack_int_array.rb -c --no-line-map -o "$$tmp/sui.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (string_unpack_int_array: -c)"; ok=0; }; \
	grep -Fq 'static inline sp_int sp_rb_sum(' "$$tmp/sui.c" || { echo "infer-test: FAIL (a sum over unpack(\"V*\") kept the words boxed)"; ok=0; }; \
	$(SPINEL) test/hash_store_boxed_unbounded.rb -c --no-line-map -o "$$tmp/hbu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (hash_store_boxed_unbounded: -c)"; ok=0; }; \
	! grep -q 'sp_PolyPolyHash_new' "$$tmp/hbu.c" || { echo "infer-test: FAIL (an unbounded boxed store widened a known Hash)"; ok=0; }; \
	$(SPINEL) test/hash_key_walk_param_same_name.rb -c --no-line-map -o "$$tmp/hkw.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (hash_key_walk_param_same_name: -c)"; ok=0; }; \
	grep -Fq 'static inline sp_StrIntHash * sp_A_s_w(' "$$tmp/hkw.c" && grep -Eq '^static inline sp_Str[A-Za-z]*Hash \* sp_TodoApp_s_tag_counts\(' "$$tmp/hkw.c" || { echo "infer-test: FAIL (a walk parameter boxed for a round keyed its empty Hash poly)"; ok=0; }; \
	$(SPINEL) test/container_alias_untracked_local.rb -c --no-line-map -o "$$tmp/cau.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (container_alias_untracked_local: -c)"; ok=0; }; \
	awk '/^struct sp_Area_s \{/,/^\}/' "$$tmp/cau.c" | grep -Fq 'sp_StrArray * iv_except;' || { echo "infer-test: FAIL (a local that may hold an untracked container joined an alias group and widened an Array[String])"; ok=0; }; \
	$(SPINEL) test/ivar_push_unsettled_block_value.rb -c --no-line-map -o "$$tmp/ipu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ivar_push_unsettled_block_value: -c)"; ok=0; }; \
	awk '/^struct sp_Jar_s \{/,/^\}/' "$$tmp/ipu.c" | grep -Fq 'sp_StrStrHash * iv_values;' || { echo "infer-test: FAIL (a push of a block value not typed yet made an ivar the poly Array and widened a Hash[String, String])"; ok=0; }; \
	$(SPINEL) test/struct_member_index_op_write_box.rb -c --no-line-map -o "$$tmp/smo.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (struct_member_index_op_write_box: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_Point_s \{/,/^\}/' "$$tmp/smo.c" | grep -c 'sp_int iv_[xy];')" = 2 ] && awk '/^struct sp_Pair_s \{/,/^\}/' "$$tmp/smo.c" | grep -q 'sp_RbVal iv_a;' && awk '/^struct sp_Cell_s \{/,/^\}/' "$$tmp/smo.c" | grep -q 'sp_RbVal iv_v;' || { echo "infer-test: FAIL (an index op-write through a box typed a Struct the box cannot hold, or not one it can)"; ok=0; }; \
	$(SPINEL) test/ivar_op_write_numeric_promotes.rb -c --no-line-map -o "$$tmp/iow.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ivar_op_write_numeric_promotes: -c)"; ok=0; }; \
	[ "$$(grep -E -o '(sp_float|sp_RbVal) iv_(f|g|wins|i|c|s|v|d);' "$$tmp/iow.c" | LC_ALL=C sort -u | tr '\n' ' ')" = "sp_RbVal iv_c; sp_RbVal iv_i; sp_RbVal iv_s; sp_float iv_d; sp_float iv_f; sp_float iv_g; sp_float iv_v; sp_float iv_wins; " ] && [ "$$(grep -E -c '^(static )?sp_ofloat civ_(Counter_total|Toplevel_t)( =[^;]*)?;' "$$tmp/iow.c")" = 2 ] || { echo "infer-test: FAIL (a Float ivar's arithmetic op-write with an Integer operand boxed the slot, or a mixed, boxed-operand or shift op-write narrowed one)"; ok=0; }; \
	$(SPINEL) test/boxed_string_only_transforms.rb -c --no-line-map -o "$$tmp/bst.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (boxed_string_only_transforms: -c)"; ok=0; }; \
	! grep -q 'sp_RbVal lv_r_' "$$tmp/bst.c" || { echo "infer-test: FAIL (a String-only transform on a boxed String answered boxed)"; ok=0; }; \
	$(SPINEL) test/boxed_string_own_method_answers.rb -c --no-line-map -o "$$tmp/bso.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (boxed_string_own_method_answers: -c)"; ok=0; }; \
	[ "$$(grep -o 'sp_RbVal lv_r_[a-z_]*' "$$tmp/bso.c" | sort -u | tr '\n' ' ')" = "sp_RbVal lv_r_b sp_RbVal lv_r_strip " ] || { echo "infer-test: FAIL (a program class's own b or strip answering a non-String lost its answer, or its to_str answering a String boxed the call)"; ok=0; }; \
	$(SPINEL) test/tuple_taken_apart_keeps_table.rb -c --no-line-map -o "$$tmp/tak.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (tuple_taken_apart_keeps_table: -c)"; ok=0; }; \
	[ "$$(grep -E -o 'sp_PtrArray \*( ?volatile)? *(lv_(tw_a|tw_b|gr_m|pt_a|pt_b|lp_a|en_a)|cst_(COLS|SIZES))\b' "$$tmp/tak.c" | sed 's/.*[ *]//' | LC_ALL=C sort -u | tr '\n' ' ')" = "cst_COLS cst_SIZES lv_en_a lv_gr_m lv_lp_a lv_pt_a lv_pt_b lv_tw_a lv_tw_b " ] && ! grep -E -q 'sp_PtrArray \*( ?volatile)? *lv_(sh_a|sh_b|kp_a|se_a|sp_a|sp_rest|ea_a|ea_c)\b' "$$tmp/tak.c" || { echo "infer-test: FAIL (a table handed out in a tuple taken apart where it lands lost its kind, or one whose tuple goes elsewhere was narrowed)"; ok=0; }; \
	$(SPINEL) test/tuple_taken_apart_in_branch_or_walk.rb -c --no-line-map -o "$$tmp/tbw.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (tuple_taken_apart_in_branch_or_walk: -c)"; ok=0; }; \
	[ "$$(grep -E -o 'sp_PtrArray \*( ?volatile)? *lv_[a-z]+_a\b' "$$tmp/tbw.c" | sed 's/.*[ *]//' | LC_ALL=C sort -u | tr '\n' ' ')" = "lv_ar_a lv_wk_a " ] || { echo "infer-test: FAIL (a tuple taken apart in a thrown-away arm or a walk block lost its table, or one whose value is read was narrowed)"; ok=0; }; \
	$(SPINEL) test/tuple_taken_apart_redefined_walk.rb -c --no-line-map -o "$$tmp/trw.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (tuple_taken_apart_redefined_walk: -c)"; ok=0; }; \
	! grep -E -q 'sp_PtrArray \*( ?volatile)? *lv_(tm_a|ew_a)\b' "$$tmp/trw.c" || { echo "infer-test: FAIL (a tuple taken apart in the block of a walk the program redefines was narrowed)"; ok=0; }; \
	$(SPINEL) test/identity_helper_arg_dropped.rb -c --no-line-map -o "$$tmp/iha.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (identity_helper_arg_dropped: -c)"; ok=0; }; \
	[ "$$(grep -E -o 'sp_PtrArray \*( ?volatile)? *(cst_SH_TBL|lv_(sh_loc|sh_flt|lp_t|cd_t|eb_t|ls_t))\b' "$$tmp/iha.c" | sed 's/.*[ *]//' | LC_ALL=C sort -u | tr '\n' ' ')" = "cst_SH_TBL lv_cd_t lv_eb_t lv_lp_t lv_ls_t lv_sh_flt lv_sh_loc " ] && ! grep -E -q 'sp_PtrArray \*( ?volatile)? *lv_(kp_t|kd_t|an_t|ld_t|yl_t|dm_t|ho_t)\b' "$$tmp/iha.c" || { echo "infer-test: FAIL (a table handed to a helper that only answers it back, the answer dropped, stayed boxed, or one the helper keeps was narrowed)"; ok=0; }; \
	if [ -f "$(RBS_INC)/rbs/parser.h" ]; then \
	! grep -E -q 'sp_PtrArray \*( ?volatile)? *lv_rb_t\b' "$$tmp/iha.c" || { echo "infer-test: FAIL (a table handed to a parameter an RBS signature types as an Array was narrowed)"; ok=0; }; \
	else echo "infer-test: identity_helper_arg_dropped's RBS-typed parameter skipped (no rbs parser)"; fi; \
	$(SPINEL) test/index_read_unsettled_local.rb -c --no-line-map -o "$$tmp/iru.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (index_read_unsettled_local: -c)"; ok=0; }; \
	! grep -q 'sp_RbVal lv_line\b' "$$tmp/iru.c" || { echo "infer-test: FAIL (an index read guessed a settling local a Hash and boxed a block parameter)"; ok=0; }; \
	$(SPINEL) test/table_row_join_keeps_kind.rb -c --no-line-map -o "$$tmp/trj.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (table_row_join_keeps_kind: -c)"; ok=0; }; \
	for v in IntArray:r1 IntArray:r2 IntArray:r3 IntArray:r4 FloatArray:f1 Item:it; do \
	  grep -q "sp_$${v%%:*} \* lv_$${v#*:} = NULL;" "$$tmp/trj.c" || { echo "infer-test: FAIL (a local joined from a table's rows or elements boxed them: $$v)"; ok=0; }; \
	done; \
	$(SPINEL) test/kwsplat_forward_keeps_positional_types.rb -c --no-line-map -o "$$tmp/kfp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (kwsplat_forward_keeps_positional_types: -c)"; ok=0; }; \
	for v in 'sp_Img \* iv_src;' 'sp_int iv_scale;' 'sp_String \* iv_name;'; do \
	  awk '/^struct sp_Enc_s \{/,/^\}/' "$$tmp/kfp.c" | grep -q "$$v" || { echo "infer-test: FAIL (a ** argument boxed a positional parameter: $$v)"; ok=0; }; \
	done; \
	$(SPINEL) test/empty_array_arm_takes_sibling_kind.rb -c --no-line-map -o "$$tmp/eat.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (empty_array_arm_takes_sibling_kind: -c)"; ok=0; }; \
	for v in IntArray:x1 IntArray:x2 IntArray:x3 IntArray:x4 FloatArray:x5 StrArray:x6 FloatArray:q4 FloatArray:q5; do \
	  grep -q "sp_$${v%%:*} \* lv_$${v#*:} = NULL;" "$$tmp/eat.c" || { echo "infer-test: FAIL (an empty [] beside an Integer, Float or String Array is not that Array: $$v)"; ok=0; }; \
	done; \
	$(SPINEL) test/range_index_unbounded_receiver.rb -c --no-line-map -o "$$tmp/riu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (range_index_unbounded_receiver: -c)"; ok=0; }; \
	! grep -q 'sp_RbVal sp_Regs__lb_rb(' "$$tmp/riu.c" || { echo "infer-test: FAIL (a Range on a receiver of no known class boxed every [] method's element read)"; ok=0; }; \
	$(SPINEL) test/poly_aref_struct_class_beside_instance_new.rb -c --no-line-map -o "$$tmp/pas.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (poly_aref_struct_class_beside_instance_new: -c)"; ok=0; }; \
	! awk '/^static.*sp_get2\(.*\) \{/,/^}/' "$$tmp/pas.c" | grep -q 'expected 0)' || { echo "infer-test: FAIL (a boxed x[a, b] that may be a Data class kept the instance dispatch of new under its class test, every class's constructor in dead code, #10325)"; ok=0; }; \
	$(SPINEL) test/class_value_new_builtin_part.rb -c --no-line-map -o "$$tmp/cvn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (class_value_new_builtin_part: -c)"; ok=0; }; \
	! awk '/^static.*sp_setting\(.*\) \{/,/^}/' "$$tmp/cvn.c" | grep -q 'sp_Money_to_i' || { echo "infer-test: FAIL (new on a builtin part made every class, and a parsed setting's to_i dispatched to Money, #10303)"; ok=0; }; \
	$(SPINEL) test/native_func_answer_own.rb -c --no-line-map -o "$$tmp/nfa.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (native_func_answer_own: -c)"; ok=0; }; \
	! awk '/^static.*sp_setting\(.*\) \{/,/^}/' "$$tmp/nfa.c" | grep -q 'sp_Money_to_i' || { echo "infer-test: FAIL (a native_func's twin answered what another call handed it, and a parsed setting's to_i dispatched to Money, #10303)"; ok=0; }; \
	$(SPINEL) test/range_index_anything_receiver.rb -c --no-line-map -o "$$tmp/ria.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (range_index_anything_receiver: -c)"; ok=0; }; \
	! grep -q 'sp_RbVal sp_Regs__lb_rb(' "$$tmp/ria.c" || { echo "infer-test: FAIL (a Range on a value from anywhere boxed every [] method's element read)"; ok=0; }; \
	$(SPINEL) test/poly_cmp_typed_len_in_place.rb -c --no-line-map -o "$$tmp/pctl.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (poly_cmp_typed_len_in_place: -c)"; ok=0; }; \
	awk '/^[a-z].* sp_walk\(.*\{$$/,/^}/' "$$tmp/pctl.c" | grep -q '= lv_pc;$$' && { echo "infer-test: FAIL (a boxed comparison against a typed Array's size held its receiver in the frame on every pass)"; ok=0; }; \
	[ "$$(awk '/^[a-z].* sp_ordered\(.*\{$$/,/^}/' "$$tmp/pctl.c" | grep -cE '_gcf\.v\[[0-9]+\] = lv_[xy];')" -ge 2 ] || { echo "infer-test: FAIL (a boxed comparison whose argument writes its receiver no longer reads the receiver first)"; ok=0; }; \
	$(SPINEL) test/poly_reader_box_key.rb -c --no-line-map -o "$$tmp/prk.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (poly_reader_box_key: -c)"; ok=0; }; \
	grep -q 'sp_PolyPolyHash_get(lv_env, ({' "$$tmp/prk.c" || { echo "infer-test: FAIL (a boxed receiver's String reader was unboxed and boxed again as a boxed Hash key, #10302)"; ok=0; }; \
	$(SPINEL) test/ivar_table_reader_name_elsewhere.rb -c --no-line-map -o "$$tmp/itn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ivar_table_reader_name_elsewhere: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_Grid_s \{/,/^\}/' "$$tmp/itn.c" | grep -c 'sp_PtrArray \* iv_[br];')" = 2 ] || { echo "infer-test: FAIL (a Struct member or another class's reader of the name boxed a class's ivar table it has no reader for)"; ok=0; }; \
	[ "$$(awk '/^struct sp_Ledger_s \{/,/^\}/' "$$tmp/itn.c" | grep -c 'sp_PolyArray \* iv_[cd];')" = 2 ] || { echo "infer-test: FAIL (an ivar table a reader hands to a dynamic call or a send narrowed)"; ok=0; }; \
	$(SPINEL) test/ivar_table_reader_record_member.rb -c --no-line-map -o "$$tmp/irm.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ivar_table_reader_record_member: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_Shelf_s \{/,/^\}/' "$$tmp/irm.c" | grep -c 'sp_PtrArray \* iv_\(items\|tags\);')" = 2 ] || { echo "infer-test: FAIL (a Struct or Data member, its constructor keyword or its each_pair boxed another class's ivar table of the name)"; ok=0; }; \
	[ "$$(awk '/^struct sp_Crate_s \{/,/^\}/' "$$tmp/irm.c" | grep -c 'sp_PolyArray \* iv_\(boxes\|lids\);')" = 2 ] || { echo "infer-test: FAIL (an ivar table send or a computed name reaches narrowed)"; ok=0; }; \
	$(SPINEL) test/ivar_table_with_subclasses.rb -c --no-line-map -o "$$tmp/its.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ivar_table_with_subclasses: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Grid|Scaled|Deep)_s \{/,/^\}/' "$$tmp/its.c" | grep -c 'sp_PtrArray \* iv_t;')" = 3 ] || { echo "infer-test: FAIL (an ivar table stayed boxed because its class has subclasses)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Counts|Labeled|Shared|Exposed|Store|OpenStore)_s \{/,/^\}/' "$$tmp/its.c" | grep -c 'sp_PolyArray \* iv_t;')" = 6 ] || { echo "infer-test: FAIL (a subclass's other rows, reader or writer narrowed its ancestor's ivar table)"; ok=0; }; \
	$(SPINEL) test/ivar_table_element_pick_receiver.rb -c --no-line-map -o "$$tmp/iep.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ivar_table_element_pick_receiver: -c)"; ok=0; }; \
	awk '/^struct sp_Reader_s \{/,/^\}/' "$$tmp/iep.c" | grep -q 'sp_PtrArray \* iv_items;' && awk '/^struct sp_Scan_s \{/,/^\}/' "$$tmp/iep.c" | grep -q 'sp_PolyArray \* iv_items;' || { echo "infer-test: FAIL (a call on t.first or t.last of a narrowing table boxed every ivar table its name's readers hand out, or narrowed the one it reads)"; ok=0; }; \
	$(SPINEL) test/poly_operator_param_held_classes.rb -c --no-line-map -o "$$tmp/pph.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (poly_operator_param_held_classes: -c)"; ok=0; }; \
	$(SPINEL) packages/csv/test/csv_parse_struct_members_typed.rb -c --no-line-map -o "$$tmp/cps.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (csv_parse_struct_members_typed: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_Point_s \{/,/^\}/' "$$tmp/cps.c" | grep -c 'sp_float iv_[xy];')" = 2 ] || { echo "infer-test: FAIL (a store in a method no call reaches typed every Struct's members, #10489)"; ok=0; }; \
	$(SPINEL) test/class_facts_row_of_table.rb -c --no-line-map -o "$$tmp/crt.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (class_facts_row_of_table: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_Cell_s \{/,/^\}/' "$$tmp/crt.c" | grep -c 'sp_int iv_[xy];')" = 2 ] || { echo "infer-test: FAIL (a key stored into a row of a table reached the table's every read and typed a Struct's members, #10520)"; ok=0; }; \
	grep -q 'sp_Vec__plus(sp_Vec \*self, sp_Vec \* lv_o)' "$$tmp/pph.c" || { echo "infer-test: FAIL (an operator on a boxed value that holds no Vec boxed Vec#+'s parameter)"; ok=0; }; \
	grep -q 'sp_Money__plus(sp_Money \*self, sp_RbVal lv_other)' "$$tmp/pph.c" || { echo "infer-test: FAIL (an operator on a boxed value that can be a Money left Money#+'s parameter narrow, #3511)"; ok=0; }; \
	$(SPINEL) test/loop_cobounded_reads.rb -c --no-line-map -o "$$tmp/lcb.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (loop_cobounded_reads: -c)"; ok=0; }; \
	[ "$$(awk '/^static inline [^(]* sp_(rb_)?(w_dot|t_sum|ei_sum|r_sum|u_sum|zip_dot)\(.*\{$$/,/^\}/' "$$tmp/lcb.c" | grep -c '_hcvr[0-9]*_[0-9]* >= ')" -ge 6 ] || \
	  { echo "infer-test: FAIL (a while, times, each_index, Range each, upto or zip over two arrays no longer reads the second one in place behind one test: hcv_end)"; ok=0; }; \
	[ "$$(awk '/^static inline [^(]* sp_(rb_)?(w_store|t_reindex)\(.*\{$$/,/^\}/' "$$tmp/lcb.c" | grep -c '_hcvr')" = 0 ] || \
	  { echo "infer-test: FAIL (a loop that stores an element or reassigns its index was emitted twice)"; ok=0; }; \
	$(SPINEL) test/each_with_index_chain_walks_array.rb -c --no-line-map -o "$$tmp/ewc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (each_with_index_chain_walks_array: -c)"; ok=0; }; \
	[ "$$(grep -cE '^static [^(]* sp_(rb_)?(dot|ints)\(.*\{$$' "$$tmp/ewc.c")" = 2 ] || { echo "infer-test: FAIL (each_with_index_chain_walks_array: dot or ints not found)"; ok=0; }; \
	[ "$$(awk '/^static [^(]* sp_(rb_)?(dot|ints)\(.*\{$$/,/^\}/' "$$tmp/ewc.c" | grep -c 'sp_Enumerator')" = 0 ] || \
	  { echo "infer-test: FAIL (a statement arr.each.with_index { } drained an Enumerator copy instead of walking the array)"; ok=0; }; \
	$(SPINEL) test/array_fill_span.rb -c --no-line-map -o "$$tmp/afs.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_fill_span: -c)"; ok=0; }; \
	[ "$$(grep -cE 'sp_(Int|Float)Array_fill_span\(' "$$tmp/afs.c")" -ge 20 ] && [ "$$(grep -cE 'sp_(Int|Float)Array_set(_nilable)?\(' "$$tmp/afs.c")" = 0 ] || \
	  { echo "infer-test: FAIL (fill on an Integer or Float Array stores slot by slot again instead of its span: sp_<K>Array_fill_span)"; ok=0; }; \
	$(SPINEL) test/each_counter_reads_in_place.rb -c --no-line-map -o "$$tmp/ecr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (each_counter_reads_in_place: -c)"; ok=0; }; \
	[ "$$(grep -cE '^static [^(]* sp_(rb_)?(dot_ewi|idot_ewi|dot_count)\(.*\{$$' "$$tmp/ecr.c")" = 3 ] || { echo "infer-test: FAIL (each_counter_reads_in_place: dot_ewi, idot_ewi or dot_count not found)"; ok=0; }; \
	[ "$$(awk '/^static [^(]* sp_(rb_)?dot_ewi\(.*\{$$/,/^\}/' "$$tmp/ecr.c" | grep -oE '_hcv[0-9]+_[0-9]+\[' | sort -u | wc -l | tr -d ' ')" = 2 ] || \
	  { echo "infer-test: FAIL (an each_with_index no longer reads its element and the other array at the counter in place: hcv_begin_walk, dot_ewi)"; ok=0; }; \
	[ "$$(awk '/^static [^(]* sp_(rb_)?idot_ewi\(.*\{$$/,/^\}/' "$$tmp/ecr.c" | grep -oE '_hcv[0-9]+_[0-9]+\[' | sort -u | wc -l | tr -d ' ')" = 2 ] || \
	  { echo "infer-test: FAIL (an each_with_index no longer reads its element and the other array at the counter in place: hcv_begin_walk, idot_ewi)"; ok=0; }; \
	[ "$$(awk '/^static [^(]* sp_(rb_)?dot_count\(.*\{$$/,/^\}/' "$$tmp/ecr.c" | grep -oE '_hcv[0-9]+_[0-9]+\[' | sort -u | wc -l | tr -d ' ')" = 2 ] || \
	  { echo "infer-test: FAIL (a counted each no longer reads its element and the other array at the counter in place: hcv_begin_walk, dot_count)"; ok=0; }; \
	$(SPINEL) test/each_with_index_map_typed.rb -c --no-line-map -o "$$tmp/ewm.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (each_with_index_map_typed: -c)"; ok=0; }; \
	[ "$$(grep -cE '^static [^(]*sp_(Float|Int)Array \* sp_(rb_)?(fmap|imap|wmap|wmap1)\(.*\{$$' "$$tmp/ewm.c")" = 4 ] || \
	  { echo "infer-test: FAIL (each_with_index_map_typed: each_with_index.map / each.with_index.map no longer answers a typed Array: infer_indexed_each_terminal)"; ok=0; }; \
	[ "$$(awk '/^static [^(]* sp_(rb_)?(fmap|imap|wmap|wmap1)\(.*\{$$/,/^\}/' "$$tmp/ewm.c" | grep -c 'Array_new_fresh')" = 4 ] || \
	  { echo "infer-test: FAIL (each_with_index_map_typed: each_with_index.map no longer fills its result at the receiver length: map_fills_fresh)"; ok=0; }; \
	$(SPINEL) test/loop_block_value_while_reads.rb -c --no-line-map -o "$$tmp/lbv.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (loop_block_value_while_reads: -c)"; ok=0; }; \
	[ "$$(awk '/^static inline [^(]* sp_(rb_)?(dots|dots_int|dots_from_one)\(.*\{$$/,/^\}/' "$$tmp/lbv.c" | grep -c '_hcvr[0-9]*_[0-9]* >= ')" -ge 3 ] || \
	  { echo "infer-test: FAIL (a while in a map block's value no longer sees the start ahead of it and reads the second row in place: hc_prev_stmt)"; ok=0; }; \
	[ "$$(awk '/^static inline [^(]* sp_(rb_)?(stepped|not_ahead|param_start)\(.*\{$$/,/^\}/' "$$tmp/lbv.c" | grep -c '_hcvr')" = 0 ] || \
	  { echo "infer-test: FAIL (a while in a block whose index the block also steps, or whose start is not the statement ahead of it, was read in place)"; ok=0; }; \
	$(SPINEL) test/loop_stop_iteration_sources.rb -c --no-line-map -o "$$tmp/lss.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (loop_stop_iteration_sources: -c)"; ok=0; }; \
	[ "$$(grep -cE '^static inline sp_o?int sp_(count_to|first_square_over|halvings)\(sp_int lv_n\) \{' "$$tmp/lss.c")" = 3 ] || { echo "infer-test: FAIL (loop_stop_iteration_sources: count_to, first_square_over or halvings not found)"; ok=0; }; \
	[ "$$(awk '/^static inline sp_o?int sp_(count_to|first_square_over|halvings)\(sp_int lv_n\) \{/,/^\}/' "$$tmp/lss.c" | grep -c 'setjmp')" = 0 ] || { echo "infer-test: FAIL (a loop whose body cannot raise StopIteration opened a handler)"; ok=0; }; \
	[ "$$(grep -c 'setjmp(sp_exc_stack' "$$tmp/lss.c")" = 7 ] || { echo "infer-test: FAIL (a loop whose body can raise StopIteration lost its handler)"; ok=0; }; \
	$(SPINEL) test/nothrow_setjmp_elision.rb -c --no-line-map -o "$$tmp/nse.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (nothrow_setjmp_elision: -c)"; ok=0; }; \
	[ "$$(grep -cE '^static inline [^;]* sp_(pure_rescue_else_ensure|pure_def_rescue|pure_rescue_mod|pure_ensure_local_return|pure_break_with_begin|div_safe_literal)\(.*\{$$' "$$tmp/nse.c")" = 6 ] || { echo "infer-test: FAIL (nothrow_setjmp_elision: pure functions not found)"; ok=0; }; \
	[ "$$(awk '/^static inline [^;]* sp_(pure_rescue_else_ensure|pure_def_rescue|pure_rescue_mod|pure_ensure_local_return|pure_break_with_begin|div_safe_literal)\(.*\{$$/,/^\}/' "$$tmp/nse.c" | grep -cE 'setjmp|volatile|sp_brk_push')" = 0 ] || { echo "infer-test: FAIL (a nothrow begin/rescue/ensure still emitted setjmp, volatile or sp_brk_push)"; ok=0; }; \
	[ "$$(awk '/^static inline [^;]* sp_(rb_)?(nonlocal_proc_return_ensure|caller_nonlocal_yield_return|caught_transitive_raise|div_may_raise|mod_float_may_raise|type_error_unbox|nomethod_nil_recv|nomethod_boxed_recv|frozen_ivar_write)\(.*\{$$/,/^\}/' "$$tmp/nse.c" | grep -c 'setjmp')" -ge 10 ] || { echo "infer-test: FAIL (a may-raise or non-local-unwind begin lost its setjmp handler)"; ok=0; }; \
	$(SPINEL) test/poly_each_struct_elsewhere.rb -c --no-line-map -o "$$tmp/pse.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (poly_each_struct_elsewhere: -c)"; ok=0; }; \
	[ "$$(grep -cE '^static inline sp_o?int sp_(run|count)\(sp_RbVal lv_ops[^;]*\{$$' "$$tmp/pse.c")" = 2 ] || { echo "infer-test: FAIL (poly_each_struct_elsewhere: run or count not found)"; ok=0; }; \
	[ "$$(awk '/^static inline sp_o?int sp_(run|count)\(sp_RbVal lv_ops[^;]*\{$$/,/^\}/' "$$tmp/pse.c" | grep -c 'sp_proc_new')" = 0 ] || { echo "infer-test: FAIL (a block over a boxed Array became a proc because a Struct the receiver cannot hold has an each)"; ok=0; }; \
	$(SPINEL) test/poly_each_struct_reaches.rb -c --no-line-map -o "$$tmp/pesr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (poly_each_struct_reaches: -c)"; ok=0; }; \
	[ "$$(awk '/ sp_show_all\(.*\) \{$$/,/^\}/' "$$tmp/pesr.c" | grep -c 'sp_proc_new')" -ge 1 ] || { echo "infer-test: FAIL (a block over a boxed value that may be a Struct lost its dispatch)"; ok=0; }; \
	$(SPINEL) test/poly_each_split_builtin_inline.rb -c --no-line-map -o "$$tmp/psb.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (poly_each_split_builtin_inline: -c)"; ok=0; }; \
	[ "$$(grep -cE '^static inline sp_RbVal sp_(total|first_big)\(sp_RbVal lv_v\) \{$$' "$$tmp/psb.c")" = 2 ] || { echo "infer-test: FAIL (poly_each_split_builtin_inline: total or first_big not found)"; ok=0; }; \
	[ "$$(awk '/^static inline sp_RbVal sp_(total|first_big)\(sp_RbVal lv_v\) \{$$/,/^\}/' "$$tmp/psb.c" | grep -c 'sp_poly_iter_walk')" = 2 ] || { echo "infer-test: FAIL (a block over a boxed Array went only through the dispatch beside a class with its own each)"; ok=0; }; \
	[ "$$(awk '/^static [^;]*_proc_nest3_[0-9]+\(.*\) \{$$/,/^\}/' "$$tmp/psb.c" | grep -c 'sp_poly_iter_walk')" = 0 ] || { echo "infer-test: FAIL (a boxed each in a split's dispatch arm split again in the arm's proc)"; ok=0; }; \
	$(SPINEL) test/loop_stop_iteration_kept_blocks.rb -c --no-line-map -o "$$tmp/lsk.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (loop_stop_iteration_kept_blocks: -c)"; ok=0; }; \
	[ "$$(grep -c 'setjmp(sp_exc_stack' "$$tmp/lsk.c")" = 4 ] || { echo "infer-test: FAIL (a kept block that may raise StopIteration left a loop without its handler)"; ok=0; }; \
	$(SPINEL) test/loop_stop_iteration_kept_yield.rb -c --no-line-map -o "$$tmp/lky.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (loop_stop_iteration_kept_yield: -c)"; ok=0; }; \
	[ "$$(grep -c 'setjmp(sp_exc_stack' "$$tmp/lky.c")" = 1 ] || { echo "infer-test: FAIL (a block a kept proc yields to left a loop without its handler)"; ok=0; }; \
	$(SPINEL) test/object_array_element_receiver.rb -c --no-line-map -o "$$tmp/oer.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (object_array_element_receiver: -c)"; ok=0; }; \
	grep -q 'sp_Body_step(sp_Body \*self, sp_PtrArray \* lv_bodies, sp_float lv_dt)' "$$tmp/oer.c" || { echo "infer-test: FAIL (a table handed to a method of its own element stayed boxed)"; ok=0; }; \
	grep -q 'sp_Rod_advance(sp_Rod \*self, sp_PolyArray \* lv_rods)' "$$tmp/oer.c" || { echo "infer-test: FAIL (a call on a reassigned block parameter narrowed the table it was handed)"; ok=0; }; \
	$(SPINEL) test/ivar_table_dynamic_call_held_classes.rb -c --no-line-map -o "$$tmp/idc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ivar_table_dynamic_call_held_classes: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Reader|Ledger|Board)_s \{/,/^\}/' "$$tmp/idc.c" | grep -c 'sp_PtrArray \* iv_\(items\|rows\);')" = 3 ] && grep -q 'sp_Ranker_pick(sp_Ranker \*self, sp_PtrArray \* lv_t)' "$$tmp/idc.c" || { echo "infer-test: FAIL (a call on a boxed value boxed a table of a class the value never holds)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Scan|Shelf)_s \{/,/^\}/' "$$tmp/idc.c" | grep -c 'sp_PolyArray \* iv_items;')" = 2 ] && grep -q 'sp_Sorter_pick(sp_Sorter \*self, sp_PolyArray \* lv_t)' "$$tmp/idc.c" && grep -q 'sp_Press_s_pick(sp_PolyArray \* lv_rows)' "$$tmp/idc.c" || { echo "infer-test: FAIL (a table a call on a boxed value reaches narrowed)"; ok=0; }; \
	$(SPINEL) test/object_array_constant.rb -c --no-line-map -o "$$tmp/oac.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (object_array_constant: -c)"; ok=0; }; \
	[ "$$(grep -c '^static sp_PtrArray \* cst_\(PLANETS\|STARS\|RING\) = NULL;' "$$tmp/oac.c")" = 3 ] || { echo "infer-test: FAIL (a constant table of objects stayed boxed)"; ok=0; }; \
	grep -q '^static sp_PolyArray \* cst_NAMED = NULL;' "$$tmp/oac.c" || { echo "infer-test: FAIL (a constant reached through const_get narrowed)"; ok=0; }; \
	$(SPINEL) test/elem_reader_table_escape.rb -c --no-line-map -o "$$tmp/ert.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (elem_reader_table_escape: -c)"; ok=0; }; \
	awk '/^struct sp_Scan_s \{/,/^\}/' "$$tmp/ert.c" | grep -q 'sp_PolyArray \* iv_items;' || { echo "infer-test: FAIL (a table read through a reader on an element of a narrowing table narrowed unvetted)"; ok=0; }; \
	awk '/^struct sp_Reader_s \{/,/^\}/' "$$tmp/ert.c" | grep -q 'sp_PtrArray \* iv_scans;' || { echo "infer-test: FAIL (the table whose element a reader reads stopped narrowing)"; ok=0; }; \
	$(SPINEL) test/poly_receiver_cmethod_kwarg_unbound.rb -c --no-line-map -o "$$tmp/pck.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (poly_receiver_cmethod_kwarg_unbound: -c)"; ok=0; }; \
	grep -q 'sp_StrArray \* sp_Restore_s_apply(sp_Table \* lv_table, sp_StrArray \* lv_names)' "$$tmp/pck.c" || { echo "infer-test: FAIL (a keyword-only call bound a keyword hash into a keyword method's positional parameter)"; ok=0; }; \
	$(SPINEL) test/poly_receiver_cmethod_kwarg_name_unbound.rb -c --no-line-map -o "$$tmp/pcn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (poly_receiver_cmethod_kwarg_name_unbound: -c)"; ok=0; }; \
	grep -q 'sp_IntArray \* sp_Restore_s_apply(sp_Table \* lv_table, sp_IntArray \* lv_names)' "$$tmp/pcn.c" || { echo "infer-test: FAIL (a call naming a keyword a method lacks bound its positional parameters)"; ok=0; }; \
	$(SPINEL) test/poly_dispatch_type_receiver_classes.rb -c --no-line-map -o "$$tmp/pdt.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (poly_dispatch_type_receiver_classes: -c)"; ok=0; }; \
	grep -q 'sp_int sp_as_int(sp_int lv_i) {' "$$tmp/pdt.c" && grep -q 'sp_oint sp_count(sp_int lv_i) {' "$$tmp/pdt.c" && grep -q 'sp_int sp_area_of(sp_int lv_i) {' "$$tmp/pdt.c" || { echo "infer-test: FAIL (a boxed call was typed from a class its receiver never holds)"; ok=0; }; \
	$(SPINEL) -e 'def run = 0' -e 'p run' -c --no-line-map -o "$$tmp/dfn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (a statement def: -c)"; ok=0; }; \
	grep -q 'SP_TU_NO_POLY_RENDER' "$$tmp/dfn.c" || { echo "infer-test: FAIL (a statement def made its name a Symbol of the program)"; ok=0; }; \
	$(SPINEL) test/no_poly_values_unrun_code.rb -c --no-line-map -o "$$tmp/npu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (no_poly_values_unrun_code: -c)"; ok=0; }; \
	grep -q 'SP_TU_NO_POLY_VALUES' "$$tmp/npu.c" || { echo "infer-test: FAIL (code the program never runs counted as a poly value)"; ok=0; }; \
	$(SPINEL) test/no_poly_values_dropped.rb -c --no-line-map -o "$$tmp/npd.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (no_poly_values_dropped: -c)"; ok=0; }; \
	grep -q 'SP_TU_NO_POLY_VALUES' "$$tmp/npd.c" || { echo "infer-test: FAIL (a value the program throws away counted as a poly value)"; ok=0; }; \
	$(SPINEL) test/no_poly_values_program_tail.rb -c --no-line-map -o "$$tmp/npt.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (no_poly_values_program_tail: -c)"; ok=0; }; \
	grep -q 'SP_TU_NO_POLY_VALUES' "$$tmp/npt.c" && grep -q 'static sp_Box sp_Box_new(' "$$tmp/npt.c" || { echo "infer-test: FAIL (the program's last statement counted as a value it answers)"; ok=0; }; \
	$(SPINEL) -e 'module Host' -e '  ffi_func :abs, [:int], :int' -e 'end' -e 'module Fn' -e '  def self.run = Host.abs(-3)' -e 'end' -e 'p Fn.run' -c --no-line-map -o "$$tmp/npf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (an ffi_func program: -c)"; ok=0; }; \
	grep -q 'SP_TU_NO_POLY_VALUES' "$$tmp/npf.c" || { echo "infer-test: FAIL (an ffi_func's argument list counted as a poly value)"; ok=0; }; \
	for t in $(patsubst test/%.rb,%,$(shell grep -l '^\# spinel: infer-ivar-get$$' test/*.rb)); do \
	  $(SPINEL) test/$$t.rb -c --no-line-map -o "$$tmp/ivg.c" >/dev/null 2>&1 || { echo "infer-test: FAIL ($$t: -c)"; ok=0; }; \
	  ! grep -Eq 'else if \(_t[0-9]+.tag == SP_TAG_CLASS\)' "$$tmp/ivg.c" || { echo "infer-test: FAIL ($$t: an instance-only getter boxes class ivars)"; ok=0; }; \
	done; \
	$(SPINEL) test/poly_length_unbuilt_class.rb -c --no-line-map -o "$$tmp/plu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (poly_length_unbuilt_class: -c)"; ok=0; }; \
	grep -q 'sp_int sp_count(sp_RbVal lv_x) {' "$$tmp/plu.c" || { echo "infer-test: FAIL (a class nothing constructs widened a poly receiver's return)"; ok=0; }; \
	$(SPINEL) test/builtin_class_const_call_skips_class_method.rb -c --no-line-map -o "$$tmp/bcs.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (builtin_class_const_call_skips_class_method: -c)"; ok=0; }; \
	! grep -Eq 'sp_Registry_(basename|join|sqrt|note_name|note_root)' "$$tmp/bcs.c" || { echo "infer-test: FAIL (a call on a core class's constant kept a program class's method of the same name, and all it calls)"; ok=0; }; \
	$(SPINEL) test/builtin_class_const_call_keeps_marking.rb -c --no-line-map -o "$$tmp/bck.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (builtin_class_const_call_keeps_marking: -c)"; ok=0; }; \
	grep -q 'sp_Cell_s_new__m(' "$$tmp/bck.c" && grep -q 'sp_Cell_s_seed(' "$$tmp/bck.c" && grep -q 'sp_Array_s_zeros(' "$$tmp/bck.c" || { echo "infer-test: FAIL (a class value of no known class, or a reopened core class, lost the class method its call reaches)"; ok=0; }; \
	$(SPINEL) test/builtin_numeric_operator_reaches_coerce.rb -c --no-line-map -o "$$tmp/bnc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (builtin_numeric_operator_reaches_coerce: -c)"; ok=0; }; \
	grep -q 'sp_Meters__plus(' "$$tmp/bnc.c" && grep -q 'sp_Meters__minus(' "$$tmp/bnc.c" && grep -q 'sp_Meters__star(' "$$tmp/bnc.c" && grep -q 'sp_Meters__slash(' "$$tmp/bnc.c" && grep -q 'sp_Meters__star_star(' "$$tmp/bnc.c" || { echo "infer-test: FAIL (a Rational's operator with an operand that has coerce lost the operator coerce hands the call to)"; ok=0; }; \
	$(SPINEL) test/builtin_value_kinds_skip_program_method.rb -c --no-line-map -o "$$tmp/bvk.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (builtin_value_kinds_skip_program_method: -c)"; ok=0; }; \
	! grep -Eq 'sp_Probe_(helper_|freeze|source|to_a|year|numerator|real|pre_match)' "$$tmp/bvk.c" || { echo "infer-test: FAIL (a call on a Regexp, Range, Time, Rational, Complex or MatchData kept a program class's method of the same name, and all it calls)"; ok=0; }; \
	$(SPINEL) test/infer/p_self_inherited_run_time_class.rb -o "$$tmp/psi" >/dev/null 2>&1 && "$$tmp/psi" | grep '@' | sed 's/0x[0-9a-f]*/XX/' | cmp -s - test/infer/p_self_inherited_run_time_class.rb.expected || { echo "infer-test: FAIL (p self in a method a class inherits did not print the object by its own class)"; ok=0; }; \
	$(SPINEL) test/unreferenced_class_no_object_machinery.rb -c --no-line-map -o "$$tmp/unr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (unreferenced_class_no_object_machinery: -c)"; ok=0; }; \
	! grep -Eq 'sp_obj_(inspect|to_s)_sw|sp_insp_|sp_Never[A-Za-z]*_new\(' "$$tmp/unr.c" || { echo "infer-test: FAIL (classes nothing builds got the object switches, their hooks or a constructor)"; ok=0; }; \
	$(SPINEL) test/byref_string_selective_volatile.rb -c --no-line-map -o "$$tmp/bsv.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (byref_string_selective_volatile: -c)"; ok=0; }; \
	for m in rb_plain_append unrelated_begin; do \
	  grep -q "sp_$$m($(STR_BYREF_S)) {" "$$tmp/bsv.c" || { echo "infer-test: FAIL (an ordinary borrowed String gained volatile: $$m)"; ok=0; }; \
	done; \
	for m in leaf relay forward mixed block_leaf rb_kw_block_leaf; do \
	  grep -q "sp_$$m(sp_String \* lv_s) {" "$$tmp/bsv.c" || { echo "infer-test: FAIL (a borrowed setjmp-live String is not the shared handle, which a longjmp cannot clobber: $$m)"; ok=0; }; \
	done; \
	for cls in Parent Child Explicit; do \
	  grep -q "sp_$${cls}_decorate(sp_$$cls \*self, sp_String \* lv_s) {" "$$tmp/bsv.c" || { echo "infer-test: FAIL (a setjmp-live String handed through super is not the shared handle: $$cls)"; ok=0; }; \
	done; \
	for param in optional post; do \
	  grep -Eq "sp_String \* lv__y[0-9]+_B[0-9]+_[A-Za-z0-9_]+_$${param} =" "$$tmp/bsv.c" || { echo "infer-test: FAIL (a yielded block alias of a setjmp-live String is not the shared handle: $$param)"; ok=0; }; \
	done; \
	grep -q 'sp_rb_kw_leaf(sp_String \* lv_s, $(STR_SLOT_C) lv_suffix) {' "$$tmp/bsv.c" && \
	grep -q 'sp_two_slots($(STR_BYREF_PLAIN), sp_String \* lv_guarded) {' "$$tmp/bsv.c" || { echo "infer-test: FAIL (the shared handle of a setjmp-live String is not selective per parameter or through keywords)"; ok=0; }; \
	$(SPINEL) test/gc_root_stmt_local_arg.rb -c --no-line-map -o "$$tmp/rsl.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (gc_root_stmt_local_arg: -c)"; ok=0; }; \
	grep -A1 -E 'sp_Vec \* _t[0-9]+ = lv_ray;' "$$tmp/rsl.c" | head -2 | grep -q 'lv_isect;' || { echo "infer-test: FAIL (a local nothing in its statement rebinds is copied into a rooted argument temp)"; ok=0; }; \
	grep -A1 -E 'sp_Vec \* _t[0-9]+ = lv_isect;' "$$tmp/rsl.c" | grep -q 'SP_GC_ROOT(_t' || { echo "infer-test: FAIL (a local its statement rebinds lost its argument temp's root)"; ok=0; }; \
	for cap in fib proc; do \
	  grep -q "typedef struct { sp_String \* \*c_s; } _$${cap}_cap_" "$$tmp/bsv.c" || { echo "infer-test: FAIL (an owned $$cap capture became a borrowed volatile slot)"; ok=0; }; \
	done; \
	grep -q 'sp_handle_bound(sp_String \* lv_s) {' "$$tmp/bsv.c" || { echo "infer-test: FAIL (a bound Method lost its shared String handle ABI)"; ok=0; }; \
	$(SPINEL) test/gc_root_fixed_param_arg.rb -c --no-line-map -o "$$tmp/rfp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (gc_root_fixed_param_arg: -c)"; ok=0; }; \
	awk '/ sp_Interp_visit\(sp_Interp \*self, .*\) \{/,/^}/' "$$tmp/rfp.c" > "$$tmp/rfp_v.c"; \
	awk '/ sp_Interp_walk\(sp_Interp \*self, .*\) \{/,/^}/' "$$tmp/rfp.c" > "$$tmp/rfp_w.c"; \
	grep -Eq '_t[0-9]+ = lv_env;' "$$tmp/rfp_v.c" && ! grep -A1 -E '_t[0-9]+ = lv_env;' "$$tmp/rfp_v.c" | grep -q 'SP_GC_ROOT' || { echo "infer-test: FAIL (a parameter the method never reassigns is copied into a rooted argument temp)"; ok=0; }; \
	grep -A1 -E '_t[0-9]+ = lv_env;' "$$tmp/rfp_w.c" | grep -q 'SP_GC_ROOT(_t' || { echo "infer-test: FAIL (a reassigned parameter's argument temp lost its root)"; ok=0; }; \
	$(SPINEL) test/infer/hash_one_class_each_value.rb -c --no-line-map -o "$$tmp/hoc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (hash_one_class_each_value: -c)"; ok=0; }; \
	grep -q 'sp_Item \* lv_B[0-9]*_[A-Za-z0-9_]*_it' "$$tmp/hoc.c" && grep -q 'sp_Item_describe((sp_Item \*)lv_B[0-9]*_[A-Za-z0-9_]*_it)' "$$tmp/hoc.c" || { echo "infer-test: FAIL (#4846 a one-class hash's each_value is not typed)"; ok=0; }; \
	$(SPINEL) test/hash_one_class_value_unbox.rb -c --no-line-map -o "$$tmp/hcu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (hash_one_class_value_unbox: -c)"; ok=0; }; \
	awk '/^static inline void \*sp_poly_unbox_cls\(.*\)\{/,/^}/' "$$tmp/hcu.c" > "$$tmp/hcu_u.c"; \
	grep -Eq 'sp_poly_unbox_cls\(sp_StrPolyHash_get\(lv_h, (lv_B[0-9]*_[A-Za-z0-9_]*_key|SP_STR_B\(\(lv_B[0-9]*_[A-Za-z0-9_]*_key \? sp_String_cstr\(lv_B[0-9]*_[A-Za-z0-9_]*_key\) : NULL\)\)|SP_STR_B\(sp_strbuf_read\(lv_B[0-9]*_[A-Za-z0-9_]*_key\)\))\), 0,' "$$tmp/hcu.c" && grep -q 'v.cls_id==cls))return v.v.p;' "$$tmp/hcu_u.c" && ! grep -q 'sp_class_le' "$$tmp/hcu_u.c" || { echo "infer-test: FAIL (a one-class Hash's object read walks the class chain instead of checking the class id inline)"; ok=0; }; \
	$(SPINEL) test/block_param_walk_name_collision.rb -c --no-line-map -o "$$tmp/bpc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (block_param_walk_name_collision: -c)"; ok=0; }; \
	grep -q 'sp_Pt \* lv_B[0-9]*_[A-Za-z0-9_]*_pt = NULL;' "$$tmp/bpc.c" || { echo "infer-test: FAIL (a write to a local whose name hashes alike boxed an object walk's block parameter)"; ok=0; }; \
	$(SPINEL) test/obj_array_self_ref_walk.rb -c --no-line-map -o "$$tmp/osr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (obj_array_self_ref_walk: -c)"; ok=0; }; \
	grep -q 'sp_PtrArray \* iv_kids;' "$$tmp/osr.c" && grep -q 'sp_PtrArray \* lv_q = NULL;' "$$tmp/osr.c" && grep -q 'sp_PolyArray \* iv_items;' "$$tmp/osr.c" || { echo "infer-test: FAIL (a tree walk ending in each made an object Array polymorphic)"; ok=0; }; \
	$(SPINEL) test/boxed_recv_class_set_binding.rb -c --no-line-map -o "$$tmp/bcs.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (boxed_recv_class_set_binding: -c)"; ok=0; }; \
	grep -q 'sp_int sp_Seq_output(sp_Seq \*self, sp_int lv_col, sp_int lv_shift)' "$$tmp/bcs.c" || { echo "infer-test: FAIL (#8530 a call on a boxed receiver bound the parameters of a class it never holds)"; ok=0; }; \
	$(SPINEL) test/class_ancestor_tests_dynamic.rb -c --no-line-map -o "$$tmp/cat.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (class_ancestor_tests_dynamic: -c)"; ok=0; }; \
	awk '/^static int sp_class_le_mod\(/,/^}/' "$$tmp/cat.c" > "$$tmp/cat_le.c"; \
	grep -q 'sp_class_anc_walk(a,b,NULL)' "$$tmp/cat_le.c" && ! grep -q 'sp_class_ancestors(' "$$tmp/cat_le.c" || { echo "infer-test: FAIL (a module-aware class test builds the ancestors array)"; ok=0; }; \
	$(SPINEL) test/infer/hash_or_write_index_setter.rb -c --no-line-map -o "$$tmp/hos.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (hash_or_write_index_setter: -c)"; ok=0; }; \
	grep -q 'sp_PolyPolyHash \* iv_traps;' "$$tmp/hos.c" && grep -q 'sp_PolyPolyHash \* iv_hooks;' "$$tmp/hos.c" || { echo "infer-test: FAIL (#4889 an index write into (@h ||= {}) left @h boxed)"; ok=0; }; \
	grep -q 'sp_OrwMem_poke(sp_OrwMem \*self, sp_int lv_addr, sp_int lv_value)' "$$tmp/hos.c" || { echo "infer-test: FAIL (#4889 a Hash index write widened an unrelated user []=)"; ok=0; }; \
	$(SPINEL) test/empty_array_default_takes_caller_kind.rb -c --no-line-map -o "$$tmp/ead.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (empty_array_default_takes_caller_kind: -c)"; ok=0; }; \
	grep -q 'sp_IntArray \* iv_storage;' "$$tmp/ead.c" && grep -q 'sp_StrArray \* iv_list;' "$$tmp/ead.c" || { echo "infer-test: FAIL (an empty [] default left the ivar its callers type boxed)"; ok=0; }; \
	grep -q 'sp_push_other(sp_PolyArray \* lv_a)' "$$tmp/ead.c" && grep -q 'sp_untouched(sp_PolyArray \* lv_xs)' "$$tmp/ead.c" || { echo "infer-test: FAIL (an empty [] default no longer widens, or lost its poly-array default)"; ok=0; }; \
	$(SPINEL) test/frozen_literal_warning_op_write.rb -c --no-line-map -o "$$tmp/flw.c" 2> "$$tmp/flw.err" >/dev/null || { echo "infer-test: FAIL (frozen_literal_warning_op_write: -c)"; ok=0; }; \
	grep -q '`text` only ever holds frozen string literals' "$$tmp/flw.err" && ! grep -Eq '`(s|m)` only ever holds frozen string literals' "$$tmp/flw.err" || { echo "infer-test: FAIL (the frozen-literal << warning is wrong about a local an op-write or and-write assigns)"; ok=0; }; \
	$(SPINEL) test/infer/define_method_literal_names_next.rb -c --no-line-map -o "$$tmp/dmr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (define_method_literal_names_next: -c)"; ok=0; }; \
	grep -q 'sp_sym sp_Maker_s_make(' "$$tmp/dmr.c" && grep -q 'sp_int sp_Maker_s_count(' "$$tmp/dmr.c" && grep -q 'sp_sym sp_Maker_s_mixed(' "$$tmp/dmr.c" || { echo "infer-test: FAIL (a next in a define_method block is read as the enclosing method's return)"; ok=0; }; \
	$(SPINEL) test/string_append_interp_int.rb -c --no-line-map -o "$$tmp/sai.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (string_append_interp_int: -c)"; ok=0; }; \
	grep -q 'sp_String_append_n(lv_out, _d[0-9]* + 1, (size_t)(sp_w_int(_d[0-9]* + 1, _t[0-9]*)' "$$tmp/sai.c" && ! grep -q 'sp_int_to_s(' "$$tmp/sai.c" || { echo "infer-test: FAIL (an appended interpolation builds a String for each Integer part)"; ok=0; }; \
	SPINEL_SPLIT_STRICT=1 $(SPINEL) --jobs=3 test/dispatch_override_param_list.rb -o "$$tmp/split" >/dev/null 2>&1 && "$$tmp/split" | cmp -s - test/dispatch_override_param_list.rb.expected || { echo "infer-test: FAIL (#4847 --jobs=3 split build)"; ok=0; }; \
	SPINEL_SPLIT_STRICT=1 $(SPINEL) --int-overflow=promote --jobs=3 test/infer/split_build_overflow_mode.rb -o "$$tmp/splitov" >/dev/null 2>&1 && [ "$$("$$tmp/splitov" 2>&1 | tr '\n' ' ')" = "18446744073709551623 36893488147419103232 " ] || { echo "infer-test: FAIL (a split build's parts are not compiled in --int-overflow=promote)"; ok=0; }; \
	SPINEL_SPLIT_STRICT=1 $(SPINEL) --int-overflow=wrap --jobs=3 test/infer/split_build_overflow_mode.rb -o "$$tmp/splitov" >/dev/null 2>&1 && [ "$$("$$tmp/splitov" 2>&1 | tr '\n' ' ')" = "7 0 " ] || { echo "infer-test: FAIL (a split build's parts are not compiled in --int-overflow=wrap)"; ok=0; }; \
	SPINEL_SPLIT_STRICT=1 $(SPINEL) --jobs=3 test/infer/split_build_sdk_decls.rb -o "$$tmp/splitsdk" >/dev/null 2>&1 && [ "$$("$$tmp/splitsdk" 2>&1)" = "42" ] || { echo "infer-test: FAIL (a split build refuses an empty declaration, or a struct whose ; follows a #pragma line, as the macOS 27 SDK headers hold)"; ok=0; }; \
	SPINEL_SPLIT_STRICT=1 SPINEL_KEEP_SPLIT=1 $(SPINEL) --jobs=2 test/dispatch_override_param_list.rb -o "$$tmp/splitm" >/dev/null 2>"$$tmp/splitm.err"; d=$$(sed -n 's/^spinel: split kept at //p' "$$tmp/splitm.err"); \
	{ [ -n "$$d" ] && cat "$$d"/sp_sys_h*.h | grep -q '^# [0-9][0-9]* ".*" 3' && grep -q '^# [0-9][0-9]* "test/dispatch_override_param_list.rb"$$' "$$d"/sp_part*.c; } || { echo "infer-test: FAIL (#8579 a split build's parts lost the line markers: system headers and the .rb are unmarked)"; ok=0; }; \
	! grep -q 'Wnullability-completeness' "$$tmp/splitm.err" || { echo "infer-test: FAIL (#8579 a split build's system headers share a file with the program, and Apple clang warns -Wnullability-completeness on its pointers)"; ok=0; }; \
	case "$$d" in /tmp/spinel_split_*) rm -rf "$$d";; esac; \
	$(SPINEL) --int-overflow=wrap test/infer/wrap_signed_overflow.rb -o "$$tmp/wso" >/dev/null 2>&1 && [ "$$("$$tmp/wso" 2>&1 | tr '\n' ' ')" = "true true true false " ] || { echo "infer-test: FAIL (--int-overflow=wrap arithmetic is signed C, whose overflow the C compiler may assume away)"; ok=0; }; \
	$(SPINEL) test/infer/file_foreach_block_streams.rb -c --no-line-map -o "$$tmp/ffbs.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (file_foreach_block_streams: -c)"; ok=0; }; \
	grep -q 'sp_file_readlines(' "$$tmp/ffbs.c" && { echo "infer-test: FAIL (File.foreach with a block reads the whole file through readlines)"; ok=0; }; \
	$(SPINEL) test/io_each_block_param_typed.rb -c --no-line-map -o "$$tmp/iebp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (io_each_block_param_typed: -c)"; ok=0; }; \
	for v in lines viaeach chomped chars; do grep -q "sp_StrArray \* lv_$$v = " "$$tmp/iebp.c" || { echo "infer-test: FAIL (an array a File's each_line/each/each_char block pushes into is not a String array: $$v)"; ok=0; }; done; \
	for v in bytes cps; do grep -q "sp_IntArray \* lv_$$v = " "$$tmp/iebp.c" || { echo "infer-test: FAIL (an array a File's each_byte/each_codepoint block pushes into is not an Integer array: $$v)"; ok=0; }; done; \
	$(SPINEL) test/io_buffer_set_value_boxed.rb -c --no-line-map -o "$$tmp/iob.c" >/dev/null 2>&1 && $(CC) -fsyntax-only -Werror=implicit-function-declaration -Ilib "$$tmp/iob.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (the emitted C calls an IO::Buffer function it does not declare)"; ok=0; }; \
	$(SPINEL) test/poly_array_break_no_setjmp.rb -c --no-line-map -o "$$tmp/pab.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (poly_array_break_no_setjmp: -c)"; ok=0; }; \
	awk '/^static .*sp_Board_[a-z_]*\(.*\) \{$$/ {b=1} b {print} b && /^}/ {b=0}' "$$tmp/pab.c" > "$$tmp/pab_board.c"; \
	[ -s "$$tmp/pab_board.c" ] && ! grep -q 'sp_brk_push' "$$tmp/pab_board.c" || { echo "infer-test: FAIL (#4916 a break out of a walk over an object array pays a setjmp)"; ok=0; }; \
	$(SPINEL) test/infer/poly_dispatch_out_of_line.rb -c --no-line-map -o "$$tmp/pdl.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (poly_dispatch_out_of_line: -c)"; ok=0; }; \
	[ "$$(grep -c '^static .*sp_pd_[0-9a-f_]*(sp_RbVal _t0) {' "$$tmp/pdl.c")" = 1 ] && [ "$$(grep -o '= sp_pd_[0-9a-f_]*(' "$$tmp/pdl.c" | wc -l | tr -d ' ')" = 2 ] || { echo "infer-test: FAIL (#4847 a poly dispatch is not one shared out-of-line function)"; ok=0; }; \
	$(SPINEL) test/infer/poly_dispatch_out_of_line.rb -c -o "$$tmp/pdl_lm.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (poly_dispatch_out_of_line: -c with line map)"; ok=0; }; \
	awk '/^#line /{seen=1; d=1; next} seen && !d && !c && !/^#/ {bad++} {d=0; c=/\\$$/} END{exit bad>0}' "$$tmp/pdl_lm.c" || { echo "infer-test: FAIL (#4940 a C line after a statement's first is not re-anchored to its Ruby line)"; ok=0; }; \
	grep -B1 '^static .*sp_pd_[0-9a-f_]*(sp_RbVal _t0) {' "$$tmp/pdl_lm.c" | grep -q '^#line 12 "test/infer/poly_dispatch_out_of_line.rb"' || { echo "infer-test: FAIL (#4928 an out-of-line dispatch function does not name the call site it came from)"; ok=0; }; \
	$(SPINEL) test/infer/poly_dispatch_out_of_line_array_subclass.rb -c --no-line-map -o "$$tmp/pdla.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (poly_dispatch_out_of_line_array_subclass: -c)"; ok=0; }; \
	[ "$$(grep -c '^static .*sp_pd_[0-9a-f_]*(sp_RbVal _t0) {' "$$tmp/pdla.c")" = 1 ] && [ "$$(grep -o '= sp_pd_[0-9a-f_]*(' "$$tmp/pdla.c" | wc -l | tr -d ' ')" = 2 ] || { echo "infer-test: FAIL (a poly dispatch in a program that subclasses Array is not one shared out-of-line function)"; ok=0; }; \
	$(SPINEL) test/infer/const_get_sites_shared.rb -c --no-line-map -o "$$tmp/cgs.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (const_get_sites_shared: -c)"; ok=0; }; \
	[ "$$(grep -c 'strcmp(_t[0-9]*, "K7")' "$$tmp/cgs.c")" = 1 ] && [ "$$(grep -o '= sp_pd_[0-9a-f_]*(' "$$tmp/cgs.c" | wc -l | tr -d ' ')" = 3 ] || { echo "infer-test: FAIL (#12511 the arms of a run-time const_get are copied at each site, not one shared function)"; ok=0; }; \
	[ "$$(grep -c 'sp_K7_s_v()' "$$tmp/cgs.c")" = 1 ] || { echo "infer-test: FAIL (#12511 a class method called on the Class a const_get answers is dispatched at each site, not in one shared function)"; ok=0; }; \
	$(SPINEL) test/infer/class_method_args_sites_shared.rb -c --no-line-map -o "$$tmp/cms.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (class_method_args_sites_shared: -c)"; ok=0; }; \
	[ "$$(grep -o '? sp_pd_[0-9a-f_]*(' "$$tmp/cms.c" | wc -l | tr -d ' ')" = 3 ] && [ "$$(grep -o '? sp_pd_[0-9a-f_]*(' "$$tmp/cms.c" | sort -u | wc -l | tr -d ' ')" = 1 ] || { echo "infer-test: FAIL (#12511 a class method called with arguments on the Class a const_get answers is dispatched at each site, not in one shared function)"; ok=0; }; \
	$(SPINEL) test/infer/const_get_self_sites_shared.rb -c --no-line-map -o "$$tmp/cgself.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (const_get_self_sites_shared: -c)"; ok=0; }; \
	[ "$$(grep -c 'strcmp(_t[0-9]*, "K7")' "$$tmp/cgself.c")" = 1 ] && [ "$$(grep -o '= sp_pd_[0-9a-f_]*(_t[0-9]*, _t[0-9]*)' "$$tmp/cgself.c" | wc -l | tr -d ' ')" = 3 ] || { echo "infer-test: FAIL (#12511 the arms of a run-time const_get on self in a class method are copied at each site, not one shared function)"; ok=0; }; \
	$(SPINEL) test/infer/string_handle_initialize_reader.rb -c --no-line-map -o "$$tmp/shi.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (string_handle_initialize_reader: -c)"; ok=0; }; \
	grep -q 'sp_Count_initialize(sp_Count \*self, $(STR_SLOT_C) lv_s)' "$$tmp/shi.c" && grep -q 'sp_Name_initialize(sp_Name \*self, $(STR_SLOT_C) lv_s)' "$$tmp/shi.c" && grep -q '$(STR_SLOT_C) lv_line = NULL;' "$$tmp/shi.c" && grep -q 'sp_Grow_initialize(sp_Grow \*self, sp_String \* lv_s)' "$$tmp/shi.c" || { echo "infer-test: FAIL (#6179 an initialize that only reads or keeps its String took the shared handle)"; ok=0; }; \
	$(SPINEL) test/infer/tally_typed.rb -c --no-line-map -o "$$tmp/tly.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (tally_typed: -c)"; ok=0; }; \
	grep -q '^static inline sp_IntIntHash \* sp___enum_tally__[0-9]*(' "$$tmp/tly.c" && grep -q '^static inline sp_StrIntHash \* sp___enum_tally__[0-9]*(' "$$tmp/tly.c" || { echo "infer-test: FAIL (tally over a typed array answers a boxed hash)"; ok=0; }; \
	$(SPINEL) test/infer/param_narrow_super_route.rb -c --no-line-map -o "$$tmp/psr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (param_narrow_super_route: -c)"; ok=0; }; \
	grep -q 'sp_Holder_initialize(sp_Holder \*self, sp_RbVal lv_v)' "$$tmp/psr.c" || { echo "infer-test: FAIL (a parameter reached by super was narrowed from the visible calls alone)"; ok=0; }; \
	grep -Eq 'sp_Plain_initialize\(sp_Plain \*self, sp_o?int lv_v\)' "$$tmp/psr.c" || { echo "infer-test: FAIL (the super guard stopped an unrelated parameter narrowing)"; ok=0; }; \
	$(SPINEL) test/infer/ivar_typed_array_meets_boxed_array.rb -c --no-line-map -o "$$tmp/tmb.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ivar_typed_array_meets_boxed_array: -c)"; ok=0; }; \
	grep -q 'sp_PolyArray \* iv_xs;' "$$tmp/tmb.c" || { echo "infer-test: FAIL (#5521 a slot holding only Arrays widened to a boxed value)"; ok=0; }; \
	grep -q 'sp_RbVal iv_ys;' "$$tmp/tmb.c" || { echo "infer-test: FAIL (#4196 two typed array kinds no longer box)"; ok=0; }; \
	[ "$$(grep -c 'sp_PolyArray \* iv_items;' "$$tmp/tmb.c")" = 3 ] || { echo "infer-test: FAIL (#5521 a transplanted copy of a module's array ivar widened to a boxed value)"; ok=0; }; \
	$(SPINEL) test/infer/ivar_setter_unrelated_class_same_name.rb -c --no-line-map -o "$$tmp/isu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ivar_setter_unrelated_class_same_name: -c)"; ok=0; }; \
	grep -A2 '^struct sp_State_s {' "$$tmp/isu.c" | grep -q 'sp_PtrArray \* iv_t;' || { echo "infer-test: FAIL (a setter called on another class kept a same-named ivar's table boxed)"; ok=0; }; \
	grep -A2 '^struct sp_Ctx_s {' "$$tmp/isu.c" | grep -q 'sp_FloatArray \* iv_t;' || { echo "infer-test: FAIL (a row of a boxed same-named table widened the setter's ivar)"; ok=0; }; \
	grep -A2 '^struct sp_Memo_s {' "$$tmp/isu.c" | grep -q 'sp_FloatArray \* iv_t;' || { echo "infer-test: FAIL (a memoized same-named ivar in another class is not its own Float array)"; ok=0; }; \
	$(SPINEL) test/reader_read_only_no_copy.rb -c --no-line-map -o "$$tmp/rro.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (reader_read_only_no_copy: -c)"; ok=0; }; \
	grep -q '? sp_String_cstr(_t' "$$tmp/rro.c" || { echo "infer-test: FAIL (a read-only reader read still copies the whole String)"; ok=0; }; \
	[ "$$(grep -c 'sp_str_concat(sp_String_cstr' "$$tmp/rro.c")" -le 2 ] || { echo "infer-test: FAIL (a read-only reader read copies where it need not)"; ok=0; }; \
	$(SPINEL) test/setbyte_handle_in_place.rb -c --no-line-map -o "$$tmp/sbh.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (setbyte_handle_in_place: -c)"; ok=0; }; \
	grep -qE 'sp_str_setbyte_cow\(_p|sp_String_setbyte\(' "$$tmp/sbh.c" || { echo "infer-test: FAIL (setbyte on a handle still reads the whole String out)"; ok=0; }; \
	awk '/while \\(\\(lv_i < 16LL\\)\\)/{f=1} f{print} f&&/^  }/{exit}' "$$tmp/sbh.c" | grep -q 'sp_str_concat' && { echo "infer-test: FAIL (a setbyte loop copies the String per write)"; ok=0; }; \
	$(SPINEL) test/renarrow_resets_return.rb -c --no-line-map -o "$$tmp/rrr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (renarrow_resets_return: -c)"; ok=0; }; \
	grep -q 'sp_int sp_Rng_next_u32(' "$$tmp/rrr.c" || { echo "infer-test: FAIL (a self-referential ivar through a return stayed boxed)"; ok=0; }; \
	grep -q 'sp_float sp_Rng_uniform(' "$$tmp/rrr.c" || { echo "infer-test: FAIL (the Float built from it stayed boxed)"; ok=0; }; \
	$(SPINEL) test/infer/io_buffer_get_value_unbound_offset.rb -c --no-line-map -o "$$tmp/gvu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (io_buffer_get_value_unbound_offset: -c)"; ok=0; }; \
	grep -q 'sp_int sp_Machine_twice(sp_Machine \*self, sp_int lv_x) {' "$$tmp/gvu.c" && grep -q 'sp_int sp_Machine_step(sp_Machine \*self, sp_int lv_a) {' "$$tmp/gvu.c" || { echo "infer-test: FAIL (a get_value read before its offset was bound boxed a call cycle)"; ok=0; }; \
	$(SPINEL) test/index_opassign_fused.rb -c --no-line-map -o "$$tmp/iof.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (index_opassign_fused: -c)"; ok=0; }; \
	grep -qE 'sp_IntArray \* _t[0-9]+ = lv_counts; .*(->frozen && \(unsigned long long\)|\(unsigned long long\)_t[0-9]+ < \(unsigned long long\)_hcwn?[0-9_]+\))' "$$tmp/iof.c" || { echo "infer-test: FAIL (an Integer slot's op-assign still reads and writes through two bounds checks)"; ok=0; }; \
	grep -qE 'sp_FloatArray \* _t[0-9]+ = lv_zsum; .*(->frozen && \(unsigned long long\)|\(unsigned long long\)_t[0-9]+ < \(unsigned long long\)_hcwn?[0-9_]+\))' "$$tmp/iof.c" || { echo "infer-test: FAIL (a Float slot's op-assign with a typed-array RHS is not folded in place)"; ok=0; }; \
	grep -E 'sp_IntArray \* _t[0-9]+ = lv_g;' "$$tmp/iof.c" | grep -q -- '->frozen &&' && { echo "infer-test: FAIL (an op-assign whose RHS runs code was folded through an element pointer)"; ok=0; }; \
	grep -qE 'sp_IntArray \* _t([0-9]+) = self->iv_a; SP_GC_ROOT\(_t\1\)' "$$tmp/iof.c" || { echo "infer-test: FAIL (an op-assign's receiver is unrooted while a key that can reassign it runs)"; ok=0; }; \
	$(SPINEL) test/float_opassign_nil_marked.rb -c --no-line-map -o "$$tmp/fonm.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (float_opassign_nil_marked: -c)"; ok=0; }; \
	awk '/^[a-z].* sp_zero_then_add\(.*\{$$/,/^}/' "$$tmp/fonm.c" | grep -qE 'SP_LIKELY\(\(unsigned long long\)_t[0-9]+ < \(unsigned long long\)_hcwn[0-9_]+\)' || { echo "infer-test: FAIL (a Float op-assign in a cached loop is not folded below the nil-free length of an array analyze marks as able to hold nil)"; ok=0; }; \
	awk '/^[a-z].* sp_tail_mul\(.*\{$$/,/^}/' "$$tmp/fonm.c" | grep -qE '!SP_MAY_NIL\(_t[0-9]+\) && ' || { echo "infer-test: FAIL (a Float op-assign outside a cached loop is not folded for an array analyze marks as able to hold nil)"; ok=0; }; \
	$(SPINEL) test/loop_array_header_cache.rb -c --no-line-map -o "$$tmp/lahc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (loop_array_header_cache: -c)"; ok=0; }; \
	grep -qE '^#define _SP_HCR[0-9]+\(\) .*lv_bins.*lv_counts.*lv_vals.*lv_sums' "$$tmp/lahc.c" || { echo "infer-test: FAIL (a loop that only indexes typed arrays still reads their headers at every access)"; ok=0; }; \
	grep -E '^#define _SP_HCR' "$$tmp/lahc.c" | grep -q 'lv_cur\b' && { echo "infer-test: FAIL (an array local the loop reassigns was read through a cached header)"; ok=0; }; \
	grep -E '^#define _SP_HCR' "$$tmp/lahc.c" | grep -q 'self->iv_v\b' && { echo "infer-test: FAIL (an ivar the loop writes was read through a cached header)"; ok=0; }; \
	grep -qE '^#define _SP_HCR[0-9]+\(\) .*lv_qv.*lv_qk.*lv_qs' "$$tmp/lahc.c" || { echo "infer-test: FAIL (a class test on a scalar kept a loop from caching its arrays' headers)"; ok=0; }; \
	$(SPINEL) test/range_step_header_cache.rb -c --no-line-map -o "$$tmp/rshc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (range_step_header_cache: -c)"; ok=0; }; \
	awk '/^[a-z].* sp_sieve\(.*\{$$/,/^}/' "$$tmp/rshc.c" | grep -qE '_hcd[0-9]+_[0-9]+\[_t[0-9]+\] = _t[0-9]+; else sp_IntArray_set\(lv_primes' || { echo "infer-test: FAIL (an Integer Range's step(k) { } still reads its array's header at every store, and the upto around it lost its cache)"; ok=0; }; \
	awk '/^[a-z].* sp_swaps\(.*\{$$/,/^}/' "$$tmp/rshc.c" | grep -q '^#define _SP_HCR' && { echo "infer-test: FAIL (a step loop that reassigns its array local read it through a cached header)"; ok=0; }; \
	$(SPINEL) test/loop_string_getbyte_unheld.rb -c --no-line-map -o "$$tmp/lsgu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (loop_string_getbyte_unheld: -c)"; ok=0; }; \
	for f in total edges uncached; do awk "/^[a-z].* sp_$$f\\(.*\\{\$$/,/^}/" "$$tmp/lsgu.c" | grep -qE 'getbyte_opt\((sp_String_cstr|SP_STR_B)\(lv_rows\), ' || { echo "infer-test: FAIL (String#getbyte with an arithmetic index does not read its receiver where the call needs it: $$f)"; ok=0; }; done; \
	awk '/^[a-z].* sp_(total|edges|uncached)\(.*\{$$/,/^}/' "$$tmp/lsgu.c" | grep -q 'SP_GC_ROOT(_t' && { echo "infer-test: FAIL (String#getbyte with an arithmetic index fetches and roots its receiver's bytes ahead of the index)"; ok=0; }; \
	awk '/^[a-z].* sp_built\(.*\{$$/,/^}/' "$$tmp/lsgu.c" | grep -qE 'sp_int _t([0-9]+) = [^;]*; sp_str_getbyte_opt\(SP_STR_B\(lv_rows\), _t\1\)' || { echo "infer-test: FAIL (String#getbyte with an index that allocates does not run the index ahead of the receiver's read)"; ok=0; }; \
	$(SPINEL) test/begin_while_locals_not_volatile.rb -c --no-line-map -o "$$tmp/bwv.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (begin_while_locals_not_volatile: -c)"; ok=0; }; \
	grep -qE 'volatile .* lv_(sum|v|f|n) ' "$$tmp/bwv.c" && { echo "infer-test: FAIL (a local a handler-less begin ... end while writes was declared volatile)"; ok=0; }; \
	grep -qE 'volatile sp_int lv_x ' "$$tmp/bwv.c" || { echo "infer-test: FAIL (a local a begin with a rescue writes lost its volatile)"; ok=0; }; \
	$(SPINEL) test/poly_user_relop_no_coerce.rb -c --no-line-map -o "$$tmp/urn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (poly_user_relop_no_coerce: -c)"; ok=0; }; \
	grep -q 'SP_INSTALL_HOOK(sp_user_binop_hook, sp_user_binop_dispatch);' "$$tmp/urn.c" || { echo "infer-test: FAIL (a class ordering itself with < and no coerce has no binop table for a boxed comparison)"; ok=0; }; \
	$(SPINEL) test/loop_bounded_index_read.rb -c --no-line-map -o "$$tmp/lbi.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (loop_bounded_index_read: -c)"; ok=0; }; \
	grep -qE '_hcd[0-9]+_[0-9]+\[lv_i\]' "$$tmp/lbi.c" && grep -qE '_hcd[0-9]+_[0-9]+\[lv_j\]' "$$tmp/lbi.c" || { echo "infer-test: FAIL (a read bounded by its loop's own i < a.length test still tests its index)"; ok=0; }; \
	grep -qE '_hcd[0-9]+_[0-9]+\[lv_(m|q|r|w|x|y|z)\]' "$$tmp/lbi.c" && { echo "infer-test: FAIL (a read whose index the loop does not keep in range lost its bounds test)"; ok=0; }; \
	grep -qE 'while \((\(\{ .*; )?\(lv_i < _hcl[0-9]+_[0-9]+\)' "$$tmp/lbi.c" || { echo "infer-test: FAIL (a loop that reads a[i] untested does not test i against the cached length)"; ok=0; }; \
	grep -qE 'lv_(m|q|r|w|y|z) < _hcl' "$$tmp/lbi.c" && { echo "infer-test: FAIL (a loop whose index is not kept in range tests it against the cached length)"; ok=0; }; \
	$(SPINEL) test/index_read_under_size_local.rb -c --no-line-map -o "$$tmp/irs.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (index_read_under_size_local: -c)"; ok=0; }; \
	grep -q 'sp_int lv_kk = 0;' "$$tmp/irs.c" && grep -q 'sp_int lv_sx = 0;' "$$tmp/irs.c" || { echo "infer-test: FAIL (a read under n = a.size, or under a loop that only grows an array, is still nil-capable)"; ok=0; }; \
	$(SPINEL) test/loop_bounded_index_polls.rb -c --no-line-map -o "$$tmp/lbp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (loop_bounded_index_polls: -c)"; ok=0; }; \
	grep -F 'while (({ if (SP_UNLIKELY(SP_SAFEPOINT_POLL())) sp_safepoint(), _SP_HCR' "$$tmp/lbp.c" | grep -qF 'sp_fin_run_pending(), _SP_HCR' && grep -qE '_hcd[0-9]+_[0-9]+\[lv_i\]' "$$tmp/lbp.c" || { echo "infer-test: FAIL (a loop that reads a[i] untested does not poll ahead of its i < a.length test)"; ok=0; }; \
	awk '/^[a-z].* sp_total\(.*\{$$/,/^}/' "$$tmp/lbp.c" | awk 'f { print; exit } /while \(\(\{/ { f = 1 }' | grep -qE 'SP_SAFEPOINT_POLL|SP_FIN_POLL|sp_fin_run_pending' && { echo "infer-test: FAIL (a loop that reads a[i] untested polls between its test and the read)"; ok=0; }; \
	awk '/^[a-z].* sp_back\(.*\{$$/,/^}/' "$$tmp/lbp.c" | grep -qE 'sp_fin_run_pending\(\), _SP_HCR' || { echo "infer-test: FAIL (a cached loop does not read its headers again after a finalizer runs)"; ok=0; }; \
	$(SPINEL) test/loop_chunked_polls.rb -c --no-line-map -o "$$tmp/lcr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (loop_chunked_polls: -c)"; ok=0; }; \
	$(SPINEL) test/loop_slow_pass_trap.rb -c --no-line-map -o "$$tmp/lst.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (loop_slow_pass_trap: -c)"; ok=0; }; \
	awk '/^[a-z].* sp_W_top_map\(.*\{$$/,/^}/' "$$tmp/lst.c" | grep -q 'sp_sig_' || { echo "infer-test: FAIL (a map whose pass reads what a String holds takes no signal poll at its step)"; ok=0; }; \
	awk '/^[a-z].* sp_tight_sum\(.*\{$$/,/^}/' "$$tmp/lst.c" | grep -q 'sp_sig_' && { echo "infer-test: FAIL (a map whose pass reads no String's characters takes a signal poll at each step)"; ok=0; }; \
	$(SPINEL) test/slow_pass_safepoint.rb -c --no-line-map -o "$$tmp/sps.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (slow_pass_safepoint: -c)"; ok=0; }; \
	[ "$$(awk '/^[a-z].* sp_nested_walk\(.*\{$$/,/^}/' "$$tmp/sps.c" | grep -c 'SP_SAFEPOINT_POLL')" -ge 2 ] || { echo "infer-test: FAIL (a nested walk whose pass reads what a String holds leaves its safepoint poll to the enclosing loop)"; ok=0; }; \
	awk '/^[a-z].* sp_slow_map\(.*\{$$/,/^}/' "$$tmp/sps.c" | grep -q 'SP_SAFEPOINT_POLL' || { echo "infer-test: FAIL (a map whose pass reads what a String holds takes no safepoint poll at its step)"; ok=0; }; \
	awk '/^[a-z].* sp_tight_map\(.*\{$$/,/^}/' "$$tmp/sps.c" | grep -qE 'SP_SAFEPOINT_POLL|sp_fin_pending|sp_sig_' && { echo "infer-test: FAIL (a map whose pass reads no String's characters polls at each step)"; ok=0; }; \
	awk '/^[a-z].* sp_psum\(.*\{$$/,/^}/' "$$tmp/lcr.c" | grep -qE '\} while \(SP_CHUNK_MORE\(lv_[ij], <, _pr[0-9]+\)\);' || { echo "infer-test: FAIL (a proved loop in a threaded program polls at each pass, not once per run)"; ok=0; }; \
	awk '/^[a-z].* sp_Box_sum_to\(.*\{$$/,/^}/' "$$tmp/lcr.c" | grep -qE '\} while \(SP_CHUNK_MORE\(lv_[ij], <, _pr[0-9]+\)\);' || { echo "infer-test: FAIL (a loop counted to an instance variable's bound polls at each pass, not once per run)"; ok=0; }; \
	awk '/^[a-z].* sp_Box_sum_lowered\(.*\{$$/,/^}/' "$$tmp/lcr.c" | grep -q '_pr[0-9]* = ' && { echo "infer-test: FAIL (a loop whose body lowers its bound with &&= runs in chunks to the old bound)"; ok=0; }; \
	awk '/^[a-z].* sp_(rb_)?char_count\(.*\{$$/,/^}/' "$$tmp/lcr.c" | grep -q '_pr[0-9]* = ' && { echo "infer-test: FAIL (a loop whose pass counts a String's characters runs 1024 of them between polls)"; ok=0; }; \
	awk '/^[a-z].* sp_(rb_)?char_rows\(.*\{$$/,/^}/' "$$tmp/lcr.c" | grep -qF 'while (({ if (SP_UNLIKELY(SP_SAFEPOINT_POLL())) sp_safepoint(), _SP_HCR' || { echo "infer-test: FAIL (a nested loop whose pass counts a String's characters leaves its polls to the enclosing loop)"; ok=0; }; \
	for f in yield_chars yield_grow; do awk "/^[a-z].* sp_(rb_)?$$f\\(.*\\{\$$/,/^}/" "$$tmp/lcr.c" | grep -qF 'while (({ if (SP_UNLIKELY(SP_SAFEPOINT_POLL())) sp_safepoint(), ' || { echo "infer-test: FAIL (a nested loop whose yield splices in a block that counts characters or grows its array leaves its polls to the enclosing loop: $$f)"; ok=0; }; done; \
	$(SPINEL) test/loop_chunked_polls.rb --int-overflow=wrap -c --no-line-map -o "$$tmp/lcw.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (loop_chunked_polls: -c wrap)"; ok=0; }; \
	awk '/^[a-z].* sp_Box_sum_to\(.*\{$$/,/^}/' "$$tmp/lcw.c" | grep -qF '= SP_CHUNK_RUN(lv_j, self->iv_n, 1024, 1LL, 1, 0);' || { echo "infer-test: FAIL (a chunked loop's run is not SP_CHUNK_RUN, whose wrap form counts its passes so a variable that wraps past its bound reaches a poll)"; ok=0; }; \
	$(SPINEL) test/iter_chunked_polls.rb -c --no-line-map -o "$$tmp/icp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (iter_chunked_polls: -c)"; ok=0; }; \
	for f in isum wsum byte_total; do awk "/^[a-z].* sp_$$f\\(.*\\{\$$/,/^}/" "$$tmp/icp.c" | grep -q 'sp_chunk_run_end(' || { echo "infer-test: FAIL (a block loop the region holds polls at each pass, not once per run: $$f)"; ok=0; }; done; \
	awk '/^[a-z].* sp_lens\(.*\{$$/,/^}/' "$$tmp/icp.c" | grep -q 'sp_chunk_run_end(' && { echo "infer-test: FAIL (a block loop whose pass counts a String's characters runs 1024 of them between polls)"; ok=0; }; \
	awk '/^[a-z].* sp_(rb_)?fill\(.*\{$$/,/^}/' "$$tmp/icp.c" | grep -q 'SP_CHUNK_FITS(' || { echo "infer-test: FAIL (a times whose block stores into an array has no plain loop, though no store grows its count)"; ok=0; }; \
	awk '/^[a-z].* sp_copy\(.*\{$$/,/^}/' "$$tmp/icp.c" | grep -q 'sp_chunk_run_end(' || { echo "infer-test: FAIL (an each_with_index whose block stores into an array polls at each pass)"; ok=0; }; \
	awk '/^[a-z].* sp_copy\(.*\{$$/,/^}/' "$$tmp/icp.c" | grep -q 'SP_CHUNK_FITS(' && { echo "infer-test: FAIL (an each_with_index whose block stores into an array runs a plain loop with no poll, though the store may grow the length it walks)"; ok=0; }; \
	awk '/^[a-z].* sp_until_zero\(.*\{$$/,/^}/' "$$tmp/icp.c" | grep -q 'sp_chunk_run_end(' || { echo "infer-test: FAIL (a block loop whose pass may raise polls at each pass, so a raise mid-run is not tested)"; ok=0; }; \
	grep -q '/\*@CP' "$$tmp/icp.c" "$$tmp/lcr.c" "$$tmp/lcw.c" && { echo "infer-test: FAIL (a block loop's poll marks were left in the C)"; ok=0; }; \
	$(SPINEL) test/iter_chunked_polls.rb -c -o "$$tmp/icl.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (iter_chunked_polls: -c with the line map)"; ok=0; }; \
	for f in isum wsum byte_total; do awk "/^[a-z].* sp_$$f\\(.*\\{\$$/,/^}/" "$$tmp/icl.c" | grep -q 'sp_chunk_run_end(' || { echo "infer-test: FAIL (with the line map's #line directives in its body, a block loop polls at each pass: $$f)"; ok=0; }; done; \
	$(SPINEL) test/iter_chunked_polls.rb --int-overflow=promote -c --no-line-map -o "$$tmp/icpp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (iter_chunked_polls: -c promote)"; ok=0; }; \
	awk '/^[a-z].* sp_fsum\(.*\{$$/,/^}/' "$$tmp/icpp.c" | grep -q '_hcl' || { echo "infer-test: FAIL (a Float Array's walk under promote is not held by a region)"; ok=0; }; \
	awk '/^[a-z].* sp_fsum\(.*\{$$/,/^}/' "$$tmp/icpp.c" | grep -q 'sp_chunk_run_end(' && { echo "infer-test: FAIL (a block loop under promote, where no region loop takes runs (hc_subtree_slow), runs 1024 passes between polls)"; ok=0; }; \
	$(SPINEL) test/loop_bounded_index_nested.rb -c --no-line-map -o "$$tmp/lbn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (loop_bounded_index_nested: -c)"; ok=0; }; \
	grep -qE '_hcd[0-9]+_[0-9]+\[lv_e\]' "$$tmp/lbn.c" && grep -qE '_hcd[0-9]+_[0-9]+\[lv_ie\]' "$$tmp/lbn.c" && grep -qE '_hcd[0-9]+_[0-9]+\[lv_B[0-9]*_[A-Za-z0-9_]*_wi\]' "$$tmp/lbn.c" || { echo "infer-test: FAIL (a while nested in a cached loop is not proved by its own i < a.length test)"; ok=0; }; \
	grep -qE 'while \(\(lv_e < _hcl[0-9]+_[0-9]+\)\) \{' "$$tmp/lbn.c" || { echo "infer-test: FAIL (a nested loop proved by its i < a.length test that stores no element polls in its own condition)"; ok=0; }; \
	$(SPINEL) test/loop_bounded_index_nested_quiet.rb -c --no-line-map -o "$$tmp/lbq.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (loop_bounded_index_nested_quiet: -c)"; ok=0; }; \
	awk '/^[a-z].* sp_quiet_hist\(.*\{$$/,/^}/' "$$tmp/lbq.c" | grep -qE '^ +if \(SP_UNLIKELY\(SP_SAFEPOINT_POLL\(\)\)\) sp_safepoint\(\), _SP_HCR' || { echo "infer-test: FAIL (the loop enclosing a quiet nested loop does not poll at its back-edge)"; ok=0; }; \
	grep -F 'while (({ if (SP_UNLIKELY(SP_SAFEPOINT_POLL())) sp_safepoint(), _SP_HCR' "$$tmp/lbq.c" | grep -qE '\(lv_se < _hcl[0-9]+_[0-9]+\)' || { echo "infer-test: FAIL (a nested loop that stores an element does not poll ahead of its i < a.length test)"; ok=0; }; \
	grep -qE '_hcd[0-9]+_[0-9]+\[lv_(o|ob|oi|mi)\]' "$$tmp/lbn.c" && { echo "infer-test: FAIL (a loop read a[i] untested after a nested loop polled, where the array can have shrunk)"; ok=0; }; \
	$(SPINEL) test/array_new_fill_sized.rb -c --no-line-map -o "$$tmp/anf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_new_fill_sized: -c)"; ok=0; }; \
	grep -q 'sp_IntArray_new_fill(' "$$tmp/anf.c" && grep -q 'sp_FloatArray_new_fill(' "$$tmp/anf.c" || { echo "infer-test: FAIL (Array.new(n, v) on an Integer or Float array grows by n pushes instead of allocating n)"; ok=0; }; \
	$(SPINEL) test/reader_operands_pure_read.rb -c --no-line-map -o "$$tmp/rop.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (reader_operands_pure_read: -c)"; ok=0; }; \
	awk '/^[a-z].* sp_total\(/,/^}/' "$$tmp/rop.c" | grep -q 'SP_GC_ROOT(_t' && { echo "infer-test: FAIL (operands that are all pure reads were bound to rooted temps)"; ok=0; }; \
	grep -qE 'sp_IntArray \* _t[0-9]+ = sp_Loud_vals\(\(sp_Loud \*\)lv_B[0-9]*_[A-Za-z0-9_]*_l\); SP_GC_ROOT' "$$tmp/rop.c" || { echo "infer-test: FAIL (a def overriding a reader was taken for a pure field read)"; ok=0; }; \
	grep -qE '= \(lv_B[0-9]*_[A-Za-z0-9_]*_h\)->iv_data; SP_GC_ROOT\(_t' "$$tmp/rop.c" || { echo "infer-test: FAIL (a reader next to a call that reassigns it lost its ordering)"; ok=0; }; \
	$(SPINEL) test/infer/typed_array_elem_arg_types_param.rb -c --no-line-map -o "$$tmp/tae.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (typed_array_elem_arg_types_param: -c)"; ok=0; }; \
	grep -Eq 'sp_Plan_write_column\(sp_Plan \*self, sp_o?int lv_wcol\)' "$$tmp/tae.c" || { echo "infer-test: FAIL (an int-array element passed as an argument left the parameter boxed)"; ok=0; }; \
	grep -q 'sp_Plan_shout(sp_Plan \*self, $(STR_SLOT_C) lv_s)' "$$tmp/tae.c" || { echo "infer-test: FAIL (a String-array element passed as an argument left the parameter boxed)"; ok=0; }; \
	grep -q 'sp_Mixed_take(sp_Mixed \*self, sp_RbVal lv_v)' "$$tmp/tae.c" || { echo "infer-test: FAIL (a parameter whose call sites pass two element kinds must keep the boxed slot)"; ok=0; }; \
	$(SPINEL) test/infer/array_new_default_push_narrows.rb -c --no-line-map -o "$$tmp/and.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_new_default_push_narrows: -c)"; ok=0; }; \
	grep -q 'sp_FloatArray \* iv_f;' "$$tmp/and.c" && grep -q 'sp_StrArray \* iv_s;' "$$tmp/and.c" || { echo "infer-test: FAIL (an Array.new(n, default) slot pushed a parameter stayed boxed)"; ok=0; }; \
	grep -q 'sp_PolyArray \* iv_m;' "$$tmp/and.c" || { echo "infer-test: FAIL (a slot whose pushes disagree must stay boxed)"; ok=0; }; \
	grep -q 'sp_PolyArray \* iv_banks;' "$$tmp/and.c" || { echo "infer-test: FAIL (a table stored a boxed row must stay boxed)"; ok=0; }; \
	grep -q 'sp_IntArray \* iv_alias_i;' "$$tmp/and.c" && grep -q 'sp_FloatArray \* iv_alias_f;' "$$tmp/and.c" && grep -q 'sp_StrArray \* iv_seed_s;' "$$tmp/and.c" || { echo "infer-test: FAIL (an ivar written another ivar and pushed its own kind stayed boxed)"; ok=0; }; \
	grep -q 'sp_PolyArray \* iv_seed_w;' "$$tmp/and.c" || { echo "infer-test: FAIL (an ivar whose alias was pushed another kind kept its typed Array)"; ok=0; }; \
	grep -q 'sp_IntArray \* iv_kept_r;' "$$tmp/and.c" && grep -q 'sp_IntArray \* iv_kept_m;' "$$tmp/and.c" && grep -q 'sp_IntArray \* lv_kept_a = NULL;' "$$tmp/and.c" || { echo "infer-test: FAIL (an Array read out of a reader, a Struct member or an element and pushed its own kind stayed boxed)"; ok=0; }; \
	$(SPINEL) test/hc_frozen_store.rb -c --no-line-map -o "$$tmp/hfs.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (hc_frozen_store: -c)"; ok=0; }; \
	for fn in store_ints store_floats; do \
	  awk "/^[a-z].* sp_$${fn}\\(.*\\{\$$/,/^}/" "$$tmp/hfs.c" | grep -qE 'SP_LIKELY\(\(unsigned long long\)_t[0-9]+ < \(unsigned long long\)_hcw[0-9_]+\)\) _hcd' || { echo "infer-test: FAIL ($$fn: a cached store did not test its index against the write length)"; ok=0; }; \
	done; \
	awk '/^[a-z].* sp_store_maybe\(.*\{$$/,/^}/' "$$tmp/hfs.c" | grep -qE 'SP_LIKELY\(!_t[0-9]+\.nil && \(unsigned long long\)_t[0-9]+ < \(unsigned long long\)_hcw[0-9_]+\)\)' || { echo "infer-test: FAIL (store_maybe: a cached store of a value that can be nil did not test the write length)"; ok=0; }; \
	awk '/^[a-z].* sp_add_local\(.*\{$$/,/^}/' "$$tmp/hfs.c" | grep -qE 'SP_LIKELY\(\(unsigned long long\)_t[0-9]+ < \(unsigned long long\)_hcwn[0-9_]+\)\) \{' || { echo "infer-test: FAIL (add_local: a guarded op-assign fold did not test _hcwn)"; ok=0; }; \
	! awk '/^[a-z].* sp_freeze_midway\(.*\{$$/,/^}/' "$$tmp/hfs.c" | grep -q '_SP_HCR' || { echo "infer-test: FAIL (freeze_midway: a loop that calls freeze kept a cached header)"; ok=0; }; \
	! grep -qE '_hcwn?[0-9]+_[0-9]+ &&' "$$tmp/hfs.c" || { echo "infer-test: FAIL (a cached array store tested a writable flag beside its bound instead of its write length)"; ok=0; }; \
	$(SPINEL) test/infer/index_op_write_int_operand_float_elem.rb -c --no-line-map -o "$$tmp/iow.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (index_op_write_int_operand_float_elem: -c)"; ok=0; }; \
	grep -q 'sp_FloatArray \* iv_acc;' "$$tmp/iow.c" && grep -q 'sp_FloatArray \* lv_acc = ' "$$tmp/iow.c" || { echo "infer-test: FAIL (a Float Array written a[i] op= <Integer> widened to a boxed PolyArray)"; ok=0; }; \
	grep -q 'sp_PolyArray \* lv_ia = ' "$$tmp/iow.c" || { echo "infer-test: FAIL (an Integer Array written a[i] /= <Float> must widen)"; ok=0; }; \
	$(SPINEL) test/infer/float_elem_fast_paths.rb -c --no-line-map -o "$$tmp/fefp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (float_elem_fast_paths: -c)"; ok=0; }; \
	grep -qE '__typeof__\(4LL\) _t[0-9]+ = 4LL; if \(SP_LIKELY\(\(unsigned long long\)_t[0-9]+ < \(unsigned long long\)_hcwn?[0-9_]+\)' "$$tmp/fefp.c" || { echo "infer-test: FAIL (a[i] += <constant> on a Float array missed the in-place fold)"; ok=0; }; \
	$(SPINEL) test/const_literal_read.rb -c --no-line-map -o "$$tmp/clr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (const_literal_read: -c)"; ok=0; }; \
	grep -q 'sp_int_mul(lv_k, 8LL)' "$$tmp/clr.c" || { echo "infer-test: FAIL (a loop's read of a constant bound to a literal loaded its global)"; ok=0; }; \
	! grep -wE 'cst_(W|SCALE|NEG)' "$$tmp/clr.c" | grep -qvE '^static |^ *cst_(W|SCALE|NEG) = ' || { echo "infer-test: FAIL (an arithmetic read of a constant bound to a literal loaded its global)"; ok=0; }; \
	grep -q 'cst_SIZE__set ? (void)0 : sp_raise_cls([^)]*)), 16LL' "$$tmp/clr.c" || { echo "infer-test: FAIL (a flagged read of a literal constant lost its presence test)"; ok=0; }; \
	grep -q 'sp_ofloat_val(({ sp_int _t[0-9]* = lv_i; .*sp_FloatArray_oget(lv_a, ' "$$tmp/fefp.c" && ! grep -q 'SP_FLOAT_NIL_CK(' "$$tmp/fefp.c" || { echo "infer-test: FAIL (a Float array element in a binary + - * / took the up-front nil check instead of the nil-free read)"; ok=0; }; \
	grep -q 'sp_ofloat_cmp_opnd(sp_FloatArray_oget(lv_a, ' "$$tmp/fefp.c" && ! grep -q 'SP_FLOAT_NIL_CMP_CK(' "$$tmp/fefp.c" || { echo "infer-test: FAIL (a Float array element in a comparison took the up-front nil check of both operands instead of the nil-free read)"; ok=0; }; \
	$(SPINEL) test/infer/object_array_map.rb -c --no-line-map -o "$$tmp/oam.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (object_array_map: -c)"; ok=0; }; \
	grep -q 'sp_PtrArray \* iv_list;' "$$tmp/oam.c" || { echo "infer-test: FAIL (#4846 an array of one class walked by map stayed boxed)"; ok=0; }; \
	grep -q '(lv_B[0-9]*_[A-Za-z0-9_]*_x)->iv_name' "$$tmp/oam.c" || { echo "infer-test: FAIL (#4846 an element call is not a direct read)"; ok=0; }; \
	rounds=$$(SP_FIXPOINT_LOG=1 $(SPINEL) test/infer/object_array_each.rb -c --no-line-map -o "$$tmp/oae.c" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for object_array_each)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] || { echo "infer-test: FAIL (an each walk's parameter pin and its boxed binding traded the parameter every round: the fixpoint ran to its cap)"; ok=0; };; \
	esac; \
	grep -q 'sp_PtrArray \* iv_pts;' "$$tmp/oae.c" || { echo "infer-test: FAIL (an array of one class whose class defines each stayed boxed through a walk)"; ok=0; }; \
	[ "$$(grep -oE '\(lv_B[0-9]*_[A-Za-z0-9_]*_pt\)->iv_x' "$$tmp/oae.c" | sort -u | wc -l | tr -d ' ')" = 3 ] || { echo "infer-test: FAIL (an each, reverse_each or each_with_index walk over an array of one class bound its parameter boxed)"; ok=0; }; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "infer-test: pass (1 of 2)"; else exit 1; fi
infer-test-2: $(SPINEL) $(SP_RT_LIB)
	@tmp=$$(mktemp -d /tmp/spinel-infer.XXXXXX); ok=1; \
	$(SPINEL) test/object_array_map_identity.rb -c --no-line-map -o "$$tmp/oai.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile object_array_map_identity)"; ok=0; }; \
	awk '/^struct sp_Store_s \{/,/^\}/' "$$tmp/oai.c" | grep -Fq 'sp_PtrArray * iv_items;' || { echo "infer-test: FAIL (a map answering its element kept an Array of one class boxed)"; ok=0; }; \
	$(SPINEL) test/object_array_push_element_read.rb -c --no-line-map -o "$$tmp/oap.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (object_array_push_element_read: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Node|Ring|Bin)_s \{/ { c = $$2 } c && /iv_(links|members|items)/ { print c, $$1; c = "" }' "$$tmp/oap.c" | tr '\n' ' ')" = "sp_Node_s sp_PtrArray sp_Ring_s sp_PtrArray sp_Bin_s sp_PolyArray " ] || { echo "infer-test: FAIL (an element read of an Array of one class stored into another gave it no class, or one of a mixed Array narrowed it)"; ok=0; }; \
	$(SPINEL) test/ptr_array_push_poly_value.rb -c --no-line-map -o "$$tmp/pap.c" >/dev/null 2>&1 && $(SPINEL) test/ptr_array_push_poly_foreign_value.rb -c --no-line-map -o "$$tmp/paf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ptr_array_push_poly_value, ptr_array_push_poly_foreign_value: -c)"; ok=0; }; \
	[ "$$(grep -oE '^ +sp_[A-Za-z]+Array \* lv_(nodes|holes|a|b) = NULL;' "$$tmp/pap.c" | tr '\n' ' ' | tr -s ' ')" = " sp_PtrArray * lv_nodes = NULL; sp_PtrArray * lv_holes = NULL; sp_PtrArray * lv_a = NULL; sp_PtrArray * lv_b = NULL; " ] && [ "$$(grep -oE '^ +sp_[A-Za-z]+Array \* lv_(nodes|floats|later|stored) = NULL;' "$$tmp/paf.c" | tr '\n' ' ' | tr -s ' ')" = " sp_PolyArray * lv_nodes = NULL; sp_PolyArray * lv_floats = NULL; sp_PolyArray * lv_later = NULL; sp_PolyArray * lv_stored = NULL; " ] || { echo "infer-test: FAIL (a boxed value that may be the class kept an Array of one class boxed, or one that is no object of the program narrowed it)"; ok=0; }; \
	$(SPINEL) test/object_array_walk_ends_branch.rb -c --no-line-map -o "$$tmp/oaw.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (object_array_walk_ends_branch: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Bag|Box|Crate|Tray|Shelf)_s \{/ { c = $$2 } c && /iv_items/ { print c, $$1; c = "" }' "$$tmp/oaw.c" | tr '\n' ' ')" = "sp_Bag_s sp_PtrArray sp_Box_s sp_PtrArray sp_Crate_s sp_PtrArray sp_Tray_s sp_PtrArray sp_Shelf_s sp_PolyArray " ] || { echo "infer-test: FAIL (a walk ending a branch of an if, unless or case whose value is thrown away kept its Array boxed, or one whose value is read narrowed it)"; ok=0; }; \
	$(SPINEL) test/object_array_tail_walk_return.rb -c --no-line-map -o "$$tmp/oat.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (object_array_tail_walk_return: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Cell|Spot|Tile|Knot)_s \{/ { c = $$2 } c && /iv_links/ { print c, $$1; c = "" }' "$$tmp/oat.c" | tr '\n' ' ')" = "sp_Cell_s sp_PtrArray sp_Spot_s sp_PtrArray sp_Tile_s sp_PtrArray sp_Knot_s sp_PtrArray " ] || { echo "infer-test: FAIL (a method ending in a walk, after an early return, kept an Array of one class boxed)"; ok=0; }; \
	[ "$$(grep -cE '^static inline sp_PtrArray \* sp_Grid_(open|visit|mark)\(.*\);$$' "$$tmp/oat.c")" = 3 ] && grep -q '^static inline sp_RbVal sp_Grid_first_far(' "$$tmp/oat.c" && grep -qE 'sp_PtrArray \* sp_pick\(sp_PtrArray \* lv_xs' "$$tmp/oat.c" || { echo "infer-test: FAIL (a method ending in a walk, or with a bare return, answered its Array boxed, or a walk that breaks answered it narrowed)"; ok=0; }; \
	$(SPINEL) test/int_table_own_row_moves.rb -c --no-line-map -o "$$tmp/itm.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (int_table_own_row_moves: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Heap|Plain)_s \{/ { c = $$2 } c && /iv_heap/ { print c, $$1; c = "" }' "$$tmp/itm.c" | tr '\n' ' ')" = "sp_Heap_s sp_PtrArray sp_Plain_s sp_PtrArray " ] || { echo "infer-test: FAIL (a table of Integer rows that moves its own rows stayed boxed under a signature)"; ok=0; }; \
	$(SPINEL) test/int_table_row_through_second_table.rb -c --no-line-map -o "$$tmp/irt.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (int_table_row_through_second_table: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Through|AllRows)_s \{/ { c = $$2 } c && /iv_rows/ { print c, $$1; c = "" }' "$$tmp/irt.c" | tr '\n' ' ')" = "sp_Through_s sp_PolyArray sp_AllRows_s sp_PtrArray " ] || { echo "infer-test: FAIL (a table filled from a boxed Array's element through a second table narrowed, or one whose every row is an Integer Array stayed boxed)"; ok=0; }; \
	$(SPINEL) test/param_int_table_literal.rb -c --no-line-map -o "$$tmp/pitl.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (param_int_table_literal: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Grid|Holder)_s \{/ { c = $$2 } c && /iv_rows/ { print c, $$1; c = "" }' "$$tmp/pitl.c" | tr '\n' ' ')" = "sp_Grid_s sp_PtrArray sp_Holder_s sp_PtrArray " ] && grep -qE '^static inline .*sp_int sp_row_sum\(sp_PtrArray \* lv_src\);$$' "$$tmp/pitl.c" && grep -qE '^static inline .*sp_int sp_corner\(sp_PtrArray \* lv_t\);$$' "$$tmp/pitl.c" && grep -qE '^static inline .*sp_describe\(sp_PolyArray \* lv_t\);$$' "$$tmp/pitl.c" && grep -qE '^static inline .*sp_push_odd\(sp_PolyArray \* lv_t\);$$' "$$tmp/pitl.c" && grep -qE '^static inline .*sp_rb_float_sum\(sp_PtrArray \* lv_rows\);$$' "$$tmp/pitl.c" || { echo "infer-test: FAIL (a literal of Integer or Float rows passed to a method kept its parameter boxed, or one with a String row or a String pushed narrowed it)"; ok=0; }; \
	$(SPINEL) test/table_empty_row_literal.rb -c --no-line-map -o "$$tmp/terl.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (table_empty_row_literal: -c)"; ok=0; }; \
	[ "$$(grep -oE '^ +sp_[A-Za-z]+Array \* lv_[xyfwzt] = NULL;' "$$tmp/terl.c" | tr '\n' ' ' | tr -s ' ')" = " sp_PolyArray * lv_x = NULL; sp_PolyArray * lv_y = NULL; sp_PolyArray * lv_f = NULL; sp_PtrArray * lv_w = NULL; sp_PtrArray * lv_z = NULL; sp_PtrArray * lv_t = NULL; " ] && awk '/^struct sp_Grid_s \{/,/^\}/' "$$tmp/terl.c" | grep -q 'sp_PolyArray \* iv_rows;' || { echo "infer-test: FAIL (a table whose empty row was built as a general Array narrowed, or one whose empty rows are built as rows stayed boxed)"; ok=0; }; \
	if [ -f "$(RBS_INC)/rbs/parser.h" ]; then \
	$(SPINEL) test/rbs-seed/nested_array_literal_rows.rb --rbs test/rbs-seed/sig -c --no-line-map -o "$$tmp/nalr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (nested_array_literal_rows: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_Table_s \{/,/^\}/' "$$tmp/nalr.c" | grep -cE 'sp_PtrArray \* iv_(ints|floats);')" = 2 ] || { echo "infer-test: FAIL (a seeded table whose empty rows are pushed into stayed boxed)"; ok=0; }; \
	else echo "infer-test: nested_array_literal_rows skipped (no rbs parser)"; fi; \
	$(SPINEL) test/table_row_to_mutating_param.rb -c --no-line-map -o "$$tmp/trm.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (table_row_to_mutating_param: -c, a walked row handed to a method storing another kind was refused)"; ok=0; }; \
	grep -qE '^ +sp_PolyArray \* lv_t1 = NULL;$$' "$$tmp/trm.c" && grep -qE '^ +sp_PtrArray \* lv_t10 = NULL;$$' "$$tmp/trm.c" || { echo "infer-test: FAIL (a table whose walked row a method stores another kind into narrowed, or one whose rows go to no such method stayed boxed)"; ok=0; }; \
	$(SPINEL) test/table_printed_narrows.rb -c --no-line-map -o "$$tmp/tpn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (table_printed_narrows: -c)"; ok=0; }; \
	[ "$$(grep -oE '^ +sp_[A-Za-z]+Array \* lv_([xyfbezw]|errs|pts) = NULL;' "$$tmp/tpn.c" | tr '\n' ' ' | tr -s ' ')" = " sp_PtrArray * lv_x = NULL; sp_PtrArray * lv_y = NULL; sp_PtrArray * lv_f = NULL; sp_PtrArray * lv_b = NULL; sp_PtrArray * lv_e = NULL; sp_PolyArray * lv_z = NULL; sp_PolyArray * lv_w = NULL; sp_PolyArray * lv_errs = NULL; sp_PolyArray * lv_pts = NULL; " ] && grep -qE '^static inline sp_PtrArray \* sp_bump\(sp_PtrArray \* lv_t\);$$' "$$tmp/tpn.c" && awk '/^struct sp_Grid_s \{/,/^\}/' "$$tmp/tpn.c" | grep -q 'sp_PtrArray \* iv_rows;' || { echo "infer-test: FAIL (a table handed to a printer stayed boxed, or one whose p value is used or an Array of objects narrowed)"; ok=0; }; \
	$(SPINEL) test/table_printed_user_puts.rb -c --no-line-map -o "$$tmp/tpu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (table_printed_user_puts: -c)"; ok=0; }; \
	grep -qE '^ +sp_PolyArray \* lv_x = NULL;$$' "$$tmp/tpu.c" || { echo "infer-test: FAIL (a table handed to the program's own puts narrowed)"; ok=0; }; \
	$(SPINEL) test/table_walk_row_each_proc.rb -c --no-line-map -o "$$tmp/twr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (table_walk_row_each_proc: -c)"; ok=0; }; \
	awk '/^static inline sp_PolyArray \* sp_run\(sp_PtrArray \* lv_xs\) \{$$/ { f = 1 } f && /^}/ { exit } f' "$$tmp/twr.c" | grep -qE '^ +sp_IntArray \* lv_B[0-9]*_[A-Za-z0-9_]*_row = NULL;$$' || { echo "infer-test: FAIL (a walk over a parameter's table of Integer rows kept its row boxed)"; ok=0; }; \
	awk '/^static inline sp_RbVal sp_floats\(sp_PtrArray \* lv_xs\) \{$$/ { f = 1 } f && /^}/ { exit } f' "$$tmp/twr.c" | grep -qE '^ +sp_FloatArray \* lv_B[0-9]*_[A-Za-z0-9_]*_row = NULL;$$' || { echo "infer-test: FAIL (a walk over a parameter's table of Float rows kept its row boxed)"; ok=0; }; \
	$(SPINEL) test/object_array_reader_boxed_receiver.rb -c --no-line-map -o "$$tmp/orb.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (object_array_reader_boxed_receiver: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Node|Box|Crate|Pile|Bin)_s \{/ { c = $$2 } c && /iv_(links|items|first|slots)/ { print c, $$1; c = "" }' "$$tmp/orb.c" | tr '\n' ' ')" = "sp_Node_s sp_PtrArray sp_Box_s sp_PolyArray sp_Crate_s sp_PolyArray sp_Pile_s sp_PolyArray sp_Bin_s sp_PolyArray " ] || { echo "infer-test: FAIL (a reader called on a boxed value of one class kept its list boxed, or one that another class, a builtin or a foreign element could reach narrowed it)"; ok=0; }; \
	$(SPINEL) test/one_class_hash_read_local.rb -c --no-line-map -o "$$tmp/ohr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (one_class_hash_read_local: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Lru|Nd)_s \{/ { c = $$2 } /^\}/ { c = "" } c && /^ +[a-zA-Z_]+ \*? ?iv_(h|head|nxt);/ { print c, $$1, $$NF }' "$$tmp/ohr.c" | tr '\n' ' ')" = "sp_Nd_s sp_Nd iv_nxt; sp_Lru_s sp_StrPolyHash iv_h; sp_Lru_s sp_Nd iv_head; " ] || { echo "infer-test: FAIL (a one-class hash read kept in a local boxed what it reached)"; ok=0; }; \
	[ "$$(grep -c 'sp_Nd \* lv_n = NULL;' "$$tmp/ohr.c")" = 2 ] && grep -q 'sp_Lru_touch(sp_Lru \*self, sp_Nd \* lv_n) {' "$$tmp/ohr.c" && grep -q 'sp_RbVal lv_B[0-9]*_[A-Za-z0-9_]*_v = sp_box_nil();' "$$tmp/ohr.c" || { echo "infer-test: FAIL (a one-class hash read's local stayed boxed, or a mixed hash's read narrowed)"; ok=0; }; \
	$(SPINEL) test/field_from_unpassed_nil_param.rb -c --no-line-map -o "$$tmp/fnp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (field_from_unpassed_nil_param: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_[A-Za-z]+_s \{/ { c = $$2 } /^\}/ { c = "" } c && /^ +[a-zA-Z_]+ \*? ?iv_(prev|next|last|flag);/ { print c, $$1, $$NF }' "$$tmp/fnp.c" | tr '\n' ' ')" = "sp_Node_s sp_Node iv_prev; sp_Node_s sp_Node iv_next; sp_BySend_s sp_String iv_prev; sp_ByAliasMethod_s sp_String iv_prev; sp_BySuper_s sp_String iv_prev; sp_BySuperKid_s sp_String iv_prev; sp_ByZsuper_s sp_String iv_prev; sp_ByZsuperKid_s sp_String iv_prev; sp_ByBind_s sp_String iv_prev; sp_Rewritten_s sp_String iv_prev; sp_BySelfNew_s sp_String iv_prev; sp_ByCoerce_s sp_RbVal iv_last; sp_ExecTarget_s sp_RbVal iv_flag; sp_BaseInit_s sp_String iv_prev; sp_ChildNew_s sp_String iv_prev; sp_ExecA_s sp_RbVal iv_flag; sp_ExecB_s sp_RbVal iv_flag; sp_Plain_s sp_Plain iv_prev; sp_PlainKid_s sp_Plain iv_prev; " ] || { echo "infer-test: FAIL (a field written from a never-supplied nil parameter stayed boxed, or one a call can supply narrowed)"; ok=0; }; \
	$(SPINEL) test/infer/obj_array_literal_arg.rb -c --no-line-map -o "$$tmp/oal.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (obj_array_literal_arg: -c)"; ok=0; }; \
	grep -q 'sp_PtrArray \* iv_steps;' "$$tmp/oal.c" && grep -q 'sp_total(sp_PtrArray \* lv_parts' "$$tmp/oal.c" || { echo "infer-test: FAIL (an object Array literal passed as an argument stayed boxed)"; ok=0; }; \
	$(SPINEL) test/obj_array_removals.rb -c --no-line-map -o "$$tmp/oar.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (obj_array_removals: -c)"; ok=0; }; \
	grep -q 'sp_PtrArray \* iv_jobs;' "$$tmp/oar.c" && grep -q 'sp_PtrArray_pop(' "$$tmp/oar.c" && grep -q 'sp_PtrArray_shift(' "$$tmp/oar.c" && grep -q 'sp_PtrArray_delete_at(' "$$tmp/oar.c" && grep -q 'sp_PtrArray_clear(' "$$tmp/oar.c" || { echo "infer-test: FAIL (pop, shift, delete_at or clear left an array of one class boxed)"; ok=0; }; \
	$(SPINEL) test/obj_array_searches.rb -c --no-line-map -o "$$tmp/oas.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (obj_array_searches: -c)"; ok=0; }; \
	grep -q 'sp_PtrArray \* iv_wires;' "$$tmp/oas.c" && grep -q 'sp_PtrArray \* iv_points;' "$$tmp/oas.c" && grep -q 'sp_PtrArray_delete_obj(' "$$tmp/oas.c" && grep -q 'sp_PtrArray_index_obj(' "$$tmp/oas.c" && grep -q 'sp_PtrArray_count_obj(' "$$tmp/oas.c" || { echo "infer-test: FAIL (delete, include?, index, count, delete_if or keep_if left an array of one class boxed)"; ok=0; }; \
	$(SPINEL) test/array_new_fill_object_array.rb -c --no-line-map -o "$$tmp/anf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_new_fill_object_array: -c)"; ok=0; }; \
	grep -q 'sp_PtrArray \* iv_items;' "$$tmp/anf.c" && grep -q 'sp_bump(sp_Foo \* lv_f)' "$$tmp/anf.c" && grep -q 'sp_rb_sum_bytes(sp_IOBuffer \* lv_b' "$$tmp/anf.c" && grep -q 'sp_PtrArray \* sp_mk(' "$$tmp/anf.c" || { echo "infer-test: FAIL (an Array.new(n, obj) fill left an array of one class boxed)"; ok=0; }; \
	$(SPINEL) test/obj_array_walk_method_tail.rb -c --no-line-map -o "$$tmp/owt.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (obj_array_walk_method_tail: -c)"; ok=0; }; \
	for v in herd flock pack; do \
	  grep -q "sp_PtrArray \\* iv_$$v;" "$$tmp/owt.c" || { echo "infer-test: FAIL (obj_array_walk_method_tail: a walk at a method's end left @$$v boxed)"; ok=0; }; \
	done; \
	$(SPINEL) test/obj_array_filters.rb -c --no-line-map -o "$$tmp/oaf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (obj_array_filters: -c)"; ok=0; }; \
	for v in iv_herd iv_arrows iv_eggs iv_pen lv_babies lv_adults; do \
	  grep -q "sp_PtrArray \\* $$v\b" "$$tmp/oaf.c" || { echo "infer-test: FAIL (obj_array_filters: a filter left $$v boxed)"; ok=0; }; \
	done; \
	$(SPINEL) test/obj_array_self_answering_filters.rb -c --no-line-map -o "$$tmp/osa.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (obj_array_self_answering_filters: -c)"; ok=0; }; \
	for cls in Shelf Bin Queue2; do \
	  awk "/^struct sp_$${cls}_s \\{/,/^\\}/" "$$tmp/osa.c" | grep -Fq 'sp_PtrArray * iv_items;' || { echo "infer-test: FAIL (a read of delete_if, keep_if, sort! or sort_by!'s value left $$cls's @items boxed)"; ok=0; }; \
	done; \
	$(SPINEL) test/obj_array_pick_narrowed.rb -c --no-line-map -o "$$tmp/opn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (obj_array_pick_narrowed: -c)"; ok=0; }; \
	for v in by_max by_min cmp_max cmp_min pool empty one bad shrink grow; do \
	  grep -q "sp_PtrArray \\* lv_$$v\b" "$$tmp/opn.c" || { echo "infer-test: FAIL (obj_array_pick_narrowed: max_by, min_by, a comparator's max or min, or sample left $$v boxed)"; ok=0; }; \
	done; \
	$(SPINEL) test/opassign_poly_slot_class_facts.rb -c --no-line-map -o "$$tmp/opc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (opassign_poly_slot_class_facts: -c)"; ok=0; }; \
	grep -q "sp_Vec__plus(sp_Vec \*self, sp_Vec \* lv_other)" "$$tmp/opc.c" || { echo "infer-test: FAIL (opassign_poly_slot_class_facts: a boxed sum of no Vec boxed Vec#+ other)"; ok=0; }; \
	grep -A3 "struct sp_Vec_s {" "$$tmp/opc.c" | grep -q "sp_float iv_x;" || { echo "infer-test: FAIL (opassign_poly_slot_class_facts: Vec @x boxed)"; ok=0; }; \
	$(SPINEL) test/inject_empty_seed_typed.rb -c --no-line-map -o "$$tmp/ies.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (inject_empty_seed_typed: -c)"; ok=0; }; \
	for m in evens squares kept nested small; do \
	  grep -q "^static inline sp_IntArray \\* sp_$$m(" "$$tmp/ies.c" || { echo "infer-test: FAIL (inject_empty_seed_typed: an empty [] seed the block pushes Integers into left $$m boxed)"; ok=0; }; \
	done; \
	grep -q "^static inline sp_FloatArray \\* sp_odd_halves(" "$$tmp/ies.c" || { echo "infer-test: FAIL (inject_empty_seed_typed: an empty [] seed the block pushes Floats into left odd_halves boxed)"; ok=0; }; \
	$(SPINEL) test/obj_array_nested_block.rb -c --no-line-map -o "$$tmp/onb.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (obj_array_nested_block: -c)"; ok=0; }; \
	for v in arrows pts; do \
	  grep -q "sp_PtrArray \\* iv_$$v;" "$$tmp/onb.c" || { echo "infer-test: FAIL (obj_array_nested_block: a block in a walk's block left @$$v boxed)"; ok=0; }; \
	done; \
	$(SPINEL) test/array_literal_minmax_float.rb -c --no-line-map -o "$$tmp/amf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_literal_minmax_float: -c)"; ok=0; }; \
	for f in sp_rb_box_distance2 sp_Air_refill sp_Air_spend sp_floor_at_zero sp_Count_add; do \
	  body=$$(awk "/^static.* $$f\\(.*\\{\$$/,/^}/" "$$tmp/amf.c"); \
	  [ -n "$$body" ] || { echo "infer-test: FAIL (array_literal_minmax_float: no $$f)"; ok=0; }; \
	  ! echo "$$body" | grep -q -e 'Array_new' -e 'sp_ofloat' -e 'sp_oint' || { echo "infer-test: FAIL (array_literal_minmax_float: $$f builds an array or a nilable Float or Integer)"; ok=0; }; \
	done; \
	$(SPINEL) test/array_tuple_destructure.rb -c --no-line-map -o "$$tmp/atd.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_tuple_destructure: -c)"; ok=0; }; \
	for f in sp_map_range sp_map_array sp_from_literal sp_from_map sp_from_push sp_each_literal sp_each_map sp_each_push sp_map_pairs sp_rb_float_pairs sp_strike_cell; do \
	  body=$$(awk "/^static.* $$f\\(.*\\{\$$/,/^}/" "$$tmp/atd.c"); \
	  [ -n "$$body" ] || { echo "infer-test: FAIL (array_tuple_destructure: no $$f)"; ok=0; }; \
	  ! echo "$$body" | grep -q -e 'sp_RbVal' -e 'sp_box' || { echo "infer-test: FAIL (array_tuple_destructure: $$f boxes an element of a pair)"; ok=0; }; \
	done; \
	! grep -q "^static.* sp_PolyArray \\* sp_targets(" "$$tmp/atd.c" || { echo "infer-test: FAIL (array_tuple_destructure: targets returns a boxed Array of pairs)"; ok=0; }; \
	$(SPINEL) test/infer/struct_cmethod_bare_new.rb -c --no-line-map -o "$$tmp/sn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (struct_cmethod_bare_new: -c)"; ok=0; }; \
	for m in 'sp_sym iv_op;' 'sp_int iv_n;' 'sp_int iv_a;' '$(STR_SLOT_C) iv_b;' 'sp_int iv_v;'; do \
	  grep -q "$$m" "$$tmp/sn.c" || { echo "infer-test: FAIL (struct_cmethod_bare_new: member not typed: $$m)"; ok=0; }; \
	done; \
	$(SPINEL) test/infer/emit_types_fields.rb --emit-types -o "$$tmp/et.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on emit_types_fields)"; exit 1; }; \
	grep -q '"line":13,"col":5,"end_line":13,"end_col":8,"kind":"LocalVariableReadNode","name":"pts"' "$$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: a node's span, kind and name)"; ok=0; }; \
	grep -q '"line":13,"col":5,"end_line":13,"end_col":36,"kind":"CallNode","name":"map"' "$$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: the enclosing call span)"; ok=0; }; \
	grep -q '"line":6,"col":12,.*"method":"dist2","slot":"param","param":"o"' "$$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: the widened parameter is named and placed)"; ok=0; }; \
	grep -q '"method":"widen","slot":"return"' "$$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: the widened return is named)"; ok=0; }; \
	grep -q '"line":13,"col":19,.*"kind":"CallNode","name":"dist2","dispatch":"switch"' "$$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: a class switch is reported as one)"; ok=0; }; \
	grep -q '"line":13,"col":13,.*"kind":"BlockNode","inlined":true' "$$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: an inlined block is reported as one)"; ok=0; }; \
	grep -q '"line":16,"col":4,.*"kind":"CallNode","name":"widen","dispatch":"direct"' "$$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: a direct call is reported as one)"; ok=0; }; \
	grep -q '"line":6,"col":12,"end_line":6,"end_col":13,"kind":"RequiredParameterNode","name":"o","type":"poly","rbs":"untyped"' "$$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: a parameter has a record carrying the slot type)"; ok=0; }; \
	grep -q '"line":4,"col":17,.*"kind":"RequiredParameterNode","name":"x","type":"int","rbs":"Integer"' "$$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: a typed parameter record)"; ok=0; }; \
	$(SPINEL) test/infer/emit_types_nullable.rb --emit-types -o "$$tmp/etn.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on emit_types_nullable)"; exit 1; }; \
	grep -q '"line":16,"col":2,"end_line":16,"end_col":13,"kind":"CallNode","name":"\[\]","type":"string","rbs":"String","nullable":true' "$$tmp/etn.json" || { echo "infer-test: FAIL (--emit-types: a String a pick can miss is nullable)"; ok=0; }; \
	grep -q '"line":19,"col":3,.*"kind":"StringNode","type":"string","rbs":"String","nullable":false' "$$tmp/etn.json" || { echo "infer-test: FAIL (--emit-types: a String literal is not nullable)"; ok=0; }; \
	grep -q '"line":13,"col":2,.*"kind":"LocalVariableReadNode","name":"s","type":"int","rbs":"Integer","nullable":false' "$$tmp/etn.json" || { echo "infer-test: FAIL (--emit-types: an Integer local no nil reaches is not nullable)"; ok=0; }; \
	grep -q '"line":15,"col":0,.*"kind":"DefNode","name":"first_name",.*"return_nullable":true' "$$tmp/etn.json" || { echo "infer-test: FAIL (--emit-types: a method whose value a pick can miss has return_nullable)"; ok=0; }; \
	grep -q '"line":10,"col":0,.*"kind":"DefNode","name":"total",.*"return_nullable":false' "$$tmp/etn.json" || { echo "infer-test: FAIL (--emit-types: an Integer-returning method no nil reaches has return_nullable false)"; ok=0; }; \
	grep -q '"line":6,"col":0,.*"kind":"DefNode","name":"find",.*"rbs":"Symbol","owner":"Object","signature":"[^"]*","widened":true}' "$$tmp/etn.json" || { echo "infer-test: FAIL (--emit-types: an untyped return carries no return_nullable)"; ok=0; }; \
	grep -q '"line":6,"col":12,.*"kind":"RequiredParameterNode","name":"k","type":"int","rbs":"Integer","nullable":false' "$$tmp/etn.json" || { echo "infer-test: FAIL (--emit-types: a parameter record answers for its slot)"; ok=0; }; \
	$(SPINEL) test/poly_attr_writer_distinct_family_override.rb --emit-types -o "$$tmp/paf.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on distinct poly attr-writer families)"; ok=0; }; \
	grep -q '"line":17,"col":4,.*"kind":"InstanceVariableReadNode","name":"@params","type":"str_str_hash"' "$$tmp/paf.json" && \
	grep -q '"line":35,"col":4,.*"kind":"InstanceVariableReadNode","name":"@params","type":"str_str_hash"' "$$tmp/paf.json" || { echo "infer-test: FAIL (an unknown writer merged distinct @params families)"; ok=0; }; \
	grep -q '"line":16,"col":4,.*"kind":"CallNode","name":"widen","dispatch":"direct","callee":"widen"' "$$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: a direct call names its callee)"; ok=0; }; \
	grep -q '"line":13,"col":19,.*"kind":"CallNode","name":"dist2","dispatch":"switch","candidates":\["Point#dist2"\]' "$$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: a switch lists its candidate defs)"; ok=0; }; \
	grep -q '"kind":"DefNode","name":"dist2",.*"owner":"Point","signature":"(untyped) -> Integer","widened":true' "$$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: a def carries its owner and signature)"; ok=0; }; \
	grep -q '"kind":"DefNode","name":"widen",.*"owner":"Object","signature":"(untyped, Integer) -> untyped","widened":true' "$$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: a top-level def is owned by Object)"; ok=0; }; \
	grep '"kind":"DefNode","name":"x",' "$$tmp/et.json" | grep -q '"signature":"() -> Integer"' && ! grep '"kind":"DefNode","name":"x",' "$$tmp/et.json" | grep -q '"widened"' || { echo "infer-test: FAIL (--emit-types: an unwidened def carries no widened flag)"; ok=0; }; \
	$(SPINEL) test/infer/emit_types_fields.rb --emit-types -o "$$tmp/et2.json" -S > "$$tmp/et2.c" 2>/dev/null || { echo "infer-test: FAIL (--emit-types -S)"; ok=0; }; \
	cmp -s "$$tmp/et.json" "$$tmp/et2.json" && grep -q 'sp_Point_dist2' "$$tmp/et2.c" || { echo "infer-test: FAIL (--emit-types -S: the same JSON and the C in one run)"; ok=0; }; \
	$(SPINEL) test/infer/emit_types_fields.rb -S > "$$tmp/et3.c" 2>/dev/null && cmp -s "$$tmp/et2.c" "$$tmp/et3.c" || { echo "infer-test: FAIL (--emit-types -S: the C is the one -S alone emits, not the debug compile's)"; ok=0; }; \
	$(SPINEL) test/infer/emit_types_fields.rb --no-line-map --emit-types -o "$$tmp/et4.json" >/dev/null 2>&1 && cmp -s "$$tmp/et.json" "$$tmp/et4.json" || { echo "infer-test: FAIL (--emit-types: positions survive --no-line-map)"; ok=0; }; \
	printf 'def helper(x)\n  x +\nend\n' > "$$tmp/pe_lib.rb"; printf 'require_relative "pe_lib"\nputs helper(1)\n' > "$$tmp/pe.rb"; \
	(cd "$$tmp" && $(CURDIR)/$(SPINEL) pe.rb --emit-types -o pe.json 2> pe.err; test $$? -eq 1) || { echo "infer-test: FAIL (a parse error still exits 1)"; ok=0; }; \
	grep -q '^  pe_lib.rb:3:1: unexpected' "$$tmp/pe.err" || { echo "infer-test: FAIL (a parse error is placed, file:line:col, through the require map)"; cat "$$tmp/pe.err"; ok=0; }; \
	grep -q '"types": \[' "$$tmp/pe.json" && grep -q '{"file":"pe_lib.rb","line":3,"col":0,"end_line":3,"end_col":3,"severity":"error","message":"unexpected' "$$tmp/pe.json" || { echo "infer-test: FAIL (--emit-types on a parse error writes the errors as diagnostics)"; ok=0; }; \
	$(SPINEL) test/infer/emit_types_sym_proc_columns.rb --emit-types -o "$$tmp/spc.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on emit_types_sym_proc_columns)"; ok=0; }; \
	grep -q '"line":4,"col":34,"end_line":4,"end_col":35,"kind":"RequiredParameterNode","name":"s"' "$$tmp/spc.json" && \
	grep -q '"line":4,"col":19,"end_line":4,"end_col":25,"kind":"BlockNode"' "$$tmp/spc.json" || { echo "infer-test: FAIL (--emit-types: the nodes on a line with &:to_s keep their columns)"; ok=0; }; \
	printf 'p [1, 2].map(&:to_s).join(",") }\n' > "$$tmp/pe2.rb"; \
	$(SPINEL) "$$tmp/pe2.rb" -S >/dev/null 2> "$$tmp/pe2.err"; \
	grep -q 'pe2.rb:1:32: unexpected' "$$tmp/pe2.err" || { echo "infer-test: FAIL (a parse error after &:to_s is placed at its own column)"; cat "$$tmp/pe2.err"; ok=0; }; \
	$(SPINEL) test/infer/emit_types_fields.rb --warn-widen -c -o "$$tmp/ww.c" 2> "$$tmp/ww.err" >/dev/null || { echo "infer-test: FAIL (--warn-widen compiles)"; ok=0; }; \
	test "$$(grep -c ': warning: ' "$$tmp/ww.err")" = 3 && grep -q '^spinel: test/infer/emit_types_fields.rb:6:13: warning: parameter `o` of `dist2` widened to untyped' "$$tmp/ww.err" && grep -q '^spinel: test/infer/emit_types_fields.rb:11:1: warning: the return of `widen` widened' "$$tmp/ww.err" || { echo "infer-test: FAIL (--warn-widen: one warning per widened slot, at the slot, 1-based column)"; cat "$$tmp/ww.err"; ok=0; }; \
	$(SPINEL) test/infer/emit_types_fields.rb -c -o "$$tmp/nw.c" 2>&1 >/dev/null | grep -q ': warning: ' && { echo "infer-test: FAIL (a plain compile stays quiet about widening)"; ok=0; }; \
	$(SPINEL) test/infer/emit_types_fields.rb --warn-widen --no-line-map -c -o "$$tmp/ww2.c" 2>&1 >/dev/null | grep -q '^spinel: test/infer/emit_types_fields.rb:6:13: warning' || { echo "infer-test: FAIL (--warn-widen places past --no-line-map)"; ok=0; }; \
	$(SPINEL) test/defined_guard_and_quiet.rb -c -o "$$tmp/dgq.c" 2>&1 >/dev/null | grep -q 'defined nowhere' && { echo "infer-test: FAIL (a constant behind a false defined? guard on the left of && warned)"; ok=0; }; \
	printf 'Here = 1\np(defined?(::Here) && ::Lost)\n' > "$$tmp/dgw.rb"; \
	$(SPINEL) "$$tmp/dgw.rb" -c -o "$$tmp/dgw.c" 2>&1 >/dev/null | grep -q 'uninitialized constant Lost: defined nowhere' || { echo "infer-test: FAIL (a missing constant behind a true defined? guard stays warned)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_prepend_shadow.rb --emit-rbs -o "$$tmp/eps.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_prepend_shadow)"; ok=0; }; \
	[ "$$(grep -c 'def speak:' "$$tmp/eps.rbs")" = 2 ] && ! grep -q 'def __prep [0-9]' "$$tmp/eps.rbs" || { echo "infer-test: FAIL (--emit-rbs declared a prepend's hidden copy)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_prepend_copy_name.rb --emit-rbs -o "$$tmp/epc.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_prepend_copy_name)"; ok=0; }; \
	[ "$$(grep -c 'def speak:' "$$tmp/epc.rbs")" = 2 ] && grep -q 'def __prep 0 speak' "$$tmp/epc.rbs" && ! grep -q 'def __prep 1 speak' "$$tmp/epc.rbs" || { echo "infer-test: FAIL (--emit-rbs left out a method named like a prepend's hidden copy, or declared the copy)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_reads_back.rb --emit-rbs -o "$$tmp/erb.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_reads_back)"; ok=0; }; \
	! grep -q '::::' "$$tmp/erb.rbs" && ! grep -q 'def __enum' "$$tmp/erb.rbs" && [ "$$(grep -c 'def add:' "$$tmp/erb.rbs")" = 1 ] && grep -q 'self.@origin:' "$$tmp/erb.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote A::::Item, a helper method, a def per version, or a class object's ivar as an instance's)"; ok=0; }; \
	mkdir -p "$$tmp/erbsig" && cp "$$tmp/erb.rbs" "$$tmp/erbsig/" && $(SPINEL) test/infer/emit_rbs_reads_back.rb --rbs "$$tmp/erbsig" -c -o "$$tmp/erb.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (--rbs refused emit_rbs_reads_back's own --emit-rbs)"; ok=0; }; \
	$(SPINEL) test/infer/emit_types_fields.rb --warn-widen --emit-rbs -o "$$tmp/ww.rbs" 2>&1 >/dev/null | grep -q ': warning: parameter `o` of `dist2`' || { echo "infer-test: FAIL (--warn-widen warns under --emit-rbs too)"; ok=0; }; \
	grep -q '^spinel: test/infer/emit_types_fields.rb:13:28: note: passed `pts\[0\]` is untyped' "$$tmp/ww.err" && grep -q '^spinel: test/infer/emit_types_fields.rb:12:7: note: from `\[Point.new(1, 2), Point.new(3, 4)\]` is Array\[untyped\] -- born here' "$$tmp/ww.err" || { echo "infer-test: FAIL (--warn-widen: why: an inherited poly is followed to the expression it was born at)"; cat "$$tmp/ww.err"; ok=0; }; \
	grep -q '^spinel: test/infer/emit_types_fields.rb:15:7: note: passed `"s"` is String, where the slot was Integer (two kinds meet: untyped)' "$$tmp/ww.err" && grep -q '^spinel: test/infer/emit_types_fields.rb:14:7: note: and `1` is Integer' "$$tmp/ww.err" || { echo "infer-test: FAIL (--warn-widen: why: two kinds meeting name both call sites)"; cat "$$tmp/ww.err"; ok=0; }; \
	grep -q '"param":"a",.*"why":\[{"file":"test/infer/emit_types_fields.rb","line":15,"col":6,"end_line":15,"end_col":9,"role":"passed","rbs":"String","note":", where the slot was Integer (two kinds meet: untyped)"},{"file":"test/infer/emit_types_fields.rb","line":14,"col":6,"end_line":14,"end_col":7,"role":"and","rbs":"Integer"}\]' "$$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: the widening diagnostic carries its why)"; ok=0; }; \
	$(SPINEL) test/while_mul_keeps_local_kind.rb --warn-widen -c -o "$$tmp/wml.c" 2> "$$tmp/wml.err" >/dev/null || { echo "infer-test: FAIL (compile while_mul_keeps_local_kind)"; cat "$$tmp/wml.err"; ok=0; }; \
	if grep -q ': warning: ' "$$tmp/wml.err"; then echo "infer-test: FAIL (--warn-widen: a local a while multiplies keeps the kind its writes give it)"; cat "$$tmp/wml.err"; ok=0; fi; \
	$(SPINEL) test/infer/why_widen_chain.rb --warn-widen -c -o "$$tmp/wwc.c" 2> "$$tmp/wwc.err" >/dev/null || { echo "infer-test: FAIL (compile why_widen_chain)"; cat "$$tmp/wwc.err"; exit 1; }; \
	grep -q '^spinel: test/infer/why_widen_chain.rb:10:16: note: returned `v.to_s` is untyped (a candidate of the send, `Bad#to_s`, returns untyped)' "$$tmp/wwc.err" && grep -q '^spinel: test/infer/why_widen_chain.rb:7:14: note: returned `@v` is untyped' "$$tmp/wwc.err" || { echo "infer-test: FAIL (--warn-widen: why: a send on a poly receiver follows the candidate whose return degraded, not the receiver)"; cat "$$tmp/wwc.err"; ok=0; }; \
	grep -q '^spinel: test/infer/why_widen_chain.rb:15:13: note: written `\[\]` is untyped (no type of its own) (no type of its own: an empty literal); the Foo pushed into it makes an Array of objects, which has no typed form: Array\[untyped\] by representation' "$$tmp/wwc.err" || { echo "infer-test: FAIL (--warn-widen: why: an empty literal filled with objects is untyped by representation, not by the round)"; cat "$$tmp/wwc.err"; ok=0; }; \
	grep -q '^spinel: test/infer/why_widen_chain.rb:26:3: note: returned `return nil if n > 5…` is Symbol, where a `return` gives nil (two kinds meet: untyped)' "$$tmp/wwc.err" && grep -q '^spinel: test/infer/why_widen_chain.rb:26:10: note: and `nil` is nil' "$$tmp/wwc.err" || { echo "infer-test: FAIL (--warn-widen: why: a return that met two kinds names the return of the other kind)"; cat "$$tmp/wwc.err"; ok=0; }; \
	$(SPINEL) test/infer/why_widen_chain.rb -c --no-line-map -o "$$tmp/wwc2.c" 2> "$$tmp/wwc2.err" >/dev/null || { echo "infer-test: FAIL (plain compile why_widen_chain)"; cat "$$tmp/wwc2.err"; ok=0; }; \
	$(SPINEL) test/infer/why_widen_rules.rb --warn-widen --emit-types -o "$$tmp/wwr.json" 2> "$$tmp/wwr.err" >/dev/null || { echo "infer-test: FAIL (compile why_widen_rules)"; cat "$$tmp/wwr.err"; exit 1; }; \
	grep -q '^spinel: test/infer/why_widen_rules.rb:5:16: note: by `nil` is nil -- a `= nil` default and no call site typing it' "$$tmp/wwr.err" && grep -q '^spinel: test/infer/why_widen_rules.rb:6:13: note: by `{}` is untyped (no type of its own) -- an empty literal default' "$$tmp/wwr.err" || { echo "infer-test: FAIL (--warn-widen: a rule that widened a parameter says so in its words, at its subject)"; cat "$$tmp/wwr.err"; ok=0; }; \
	grep -q '^spinel: note: by construction: a splat parameter' "$$tmp/wwr.err" && grep -q '^spinel: note: never bound: no call site gives it a type' "$$tmp/wwr.err" || { echo "infer-test: FAIL (--warn-widen: a splat and a never-bound parameter say so)"; cat "$$tmp/wwr.err"; ok=0; }; \
	grep -q '^spinel: test/infer/why_widen_rules.rb:5:36: note: from `b` is untyped' "$$tmp/wwr.err" && test "$$(grep -c 'a `= nil` default and no call site' "$$tmp/wwr.err")" = 2 || { echo "infer-test: FAIL (--warn-widen: a chain reaching a rule-widened parameter ends in its words)"; cat "$$tmp/wwr.err"; ok=0; }; \
	grep -q '"param":"xs",.*"why":\[{"role":"rule","note":"by construction: a splat parameter holds the extra arguments of every call, untyped"}\]' "$$tmp/wwr.json" && grep -q '"param":"b",.*"why":\[{"file":"test/infer/why_widen_rules.rb","line":5,"col":15,"end_line":5,"end_col":18,"role":"by","rbs":"nil","note":" -- a `= nil` default' "$$tmp/wwr.json" || { echo "infer-test: FAIL (--emit-types: a rule is a why hop, with its subject when it has one)"; ok=0; }; \
	grep -q ': note: ' "$$tmp/wwc2.err" && { echo "infer-test: FAIL (a plain compile derives no origin)"; ok=0; }; \
	$(SPINEL) test/infer/class_of_known_receiver_reach.rb -c --no-line-map -o "$$tmp/ckr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile class_of_known_receiver_reach)"; exit 1; }; \
	grep -Eq 'sp_Digest_initialize\(sp_Digest \*self, $(STR_SLOT_C) lv_raw_hash\)' "$$tmp/ckr.c" || { echo "infer-test: FAIL (a handed-on .class of a known receiver let a class-value new reach every class)"; grep -E 'sp_Digest_initialize\(' "$$tmp/ckr.c" | head -1; ok=0; }; \
	$(SPINEL) test/infer/const_get_literal_reach.rb -c --no-line-map -o "$$tmp/cgl.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile const_get_literal_reach)"; exit 1; }; \
	grep -Eq 'sp_Digest_initialize\(sp_Digest \*self, $(STR_SLOT_C) lv_raw_hash\)' "$$tmp/cgl.c" || { echo "infer-test: FAIL (a literal const_get let a class-value new reach every class's initialize)"; grep -E 'sp_Digest_initialize\(' "$$tmp/cgl.c" | head -1; ok=0; }; \
	$(SPINEL) test/class_method_self_is_no_escape.rb -c --no-line-map -o "$$tmp/cms.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile class_method_self_is_no_escape)"; exit 1; }; \
	grep -Eq 'sp_Digest_initialize\(sp_Digest \*self, $(STR_SLOT_C) lv_raw_hash\)' "$$tmp/cms.c" || { echo "infer-test: FAIL (the self of def self.m let a class-value new reach every class with a class method)"; grep -E 'sp_Digest_initialize\(' "$$tmp/cms.c" | head -1; ok=0; }; \
	$(SPINEL) test/infer/unsettled_index_write.rb -c --no-line-map -o "$$tmp/u.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile unsettled_index_write)"; exit 1; }; \
	grep -Eq 'static (inline )?((__attribute__\(\(always_inline\)\)|SP_ALWAYS_INLINE) )?sp_int sp_M_s_mul\(sp_o?int [A-Za-z_]+, sp_o?int [A-Za-z_]+\)' "$$tmp/u.c" || { echo "infer-test: FAIL (an int-keyed []= on an unsettled slot poisoned the call graph)"; grep -E 'sp_M_s_mul\(' "$$tmp/u.c" | head -1; ok=0; }; \
	grep -Eq 'sp_IntArray \* *lv_xs' "$$tmp/u.c" || { echo "infer-test: FAIL (the mapped array did not settle to an int array)"; ok=0; }; \
	$(SPINEL) test/infer/int_keyed_hash.rb -c --no-line-map -o "$$tmp/k.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile int_keyed_hash)"; exit 1; }; \
	grep -Eq 'sp_IntIntHash \* *lv_h' "$$tmp/k.c" || { echo "infer-test: FAIL (a slot with no array evidence lost its int-keyed hash)"; ok=0; }; \
	$(SPINEL) test/infer/int_table_ivar_param.rb -c --no-line-map -o "$$tmp/t.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile int_table_ivar_param)"; exit 1; }; \
	grep -Eq 'static (inline )?((__attribute__\(\(always_inline\)\)|SP_ALWAYS_INLINE) )?sp_int sp_F_s_add\(sp_o?int [A-Za-z_]+, sp_o?int [A-Za-z_]+\)' "$$tmp/t.c" || { echo "infer-test: FAIL (an int table on an ivar poisoned the helper it feeds)"; grep -E 'sp_F_s_add\(' "$$tmp/t.c" | head -1; ok=0; }; \
	grep -Eq 'sp_PtrArray \* *iv_t;' "$$tmp/t.c" || { echo "infer-test: FAIL (the ivar table lost its typed representation)"; ok=0; }; \
	grep -Eq 'sp_IntArray \* *lv_row' "$$tmp/t.c" || { echo "infer-test: FAIL (a row read out of the table stayed boxed)"; ok=0; }; \
	$(SPINEL) test/infer/ivar_table_nil_only_store.rb -c --no-line-map -o "$$tmp/tn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile ivar_table_nil_only_store)"; exit 1; }; \
	for v in loc par ret; do grep -Eq "sp_PtrArray \* *iv_$$v;" "$$tmp/tn.c" || { echo "infer-test: FAIL (an ivar table that stores a nil-only value lost its typed representation: @$$v)"; ok=0; }; done; \
	$(SPINEL) test/infer/class_method_table_arg.rb -c --no-line-map -o "$$tmp/m.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile class_method_table_arg)"; exit 1; }; \
	grep -Eq 'sp_PtrArray \* *lv_rows' "$$tmp/m.c" || { echo "infer-test: FAIL (a table passed to a class method lost its typed representation)"; grep -E 'sp_M_s_consume\(' "$$tmp/m.c" | head -1; ok=0; }; \
	grep -Eq 'static (inline )?((__attribute__\(\(always_inline\)\)|SP_ALWAYS_INLINE) )?sp_int sp_F_s_mul\(sp_o?int [A-Za-z_]+, sp_o?int [A-Za-z_]+\)' "$$tmp/m.c" || { echo "infer-test: FAIL (a helper reading an element of the table bound a boxed parameter)"; grep -E 'sp_F_s_mul\(' "$$tmp/m.c" | head -1; ok=0; }; \
	$(SPINEL) test/infer/const_float_table_arg.rb -c --no-line-map -o "$$tmp/cft.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile const_float_table_arg)"; exit 1; }; \
	grep -Eq 'sp_Curve_s_land\(sp_PtrArray \* *lv_table,' "$$tmp/cft.c" || { echo "infer-test: FAIL (a constant table of Float rows passed to a class method stayed a boxed poly array)"; grep -E 'sp_Curve_s_land\(' "$$tmp/cft.c" | head -1; ok=0; }; \
	grep -Eq 'sp_o?float sp_Curve_s_spline\(sp_FloatArray \* *lv_xs, sp_FloatArray \* *lv_ys, sp_float lv_v\)' "$$tmp/cft.c" || { echo "infer-test: FAIL (a row of a constant Float table bound a boxed parameter or return)"; grep -E 'sp_Curve_s_spline\(' "$$tmp/cft.c" | head -1; ok=0; }; \
	$(SPINEL) test/const_int_table_rows.rb -c --no-line-map -o "$$tmp/cit.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile const_int_table_rows)"; exit 1; }; \
	grep -Eq 'sp_Grid_s_cell\(sp_PtrArray \* *lv_table,' "$$tmp/cit.c" || { echo "infer-test: FAIL (a constant table of Integer rows passed to a class method stayed a boxed poly array)"; grep -E 'sp_Grid_s_cell\(' "$$tmp/cit.c" | head -1; ok=0; }; \
	$(SPINEL) test/infer/return_table_across_methods.rb -c --no-line-map -o "$$tmp/r.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile return_table_across_methods)"; exit 1; }; \
	grep -Eq 'static (inline )?((__attribute__\(\(always_inline\)\)|SP_ALWAYS_INLINE) )?sp_PtrArray \* *sp_T_s_build\(' "$$tmp/r.c" || { echo "infer-test: FAIL (a method returning a table of int arrays stayed a boxed poly array)"; grep -E 'sp_T_s_build\(' "$$tmp/r.c" | head -1; ok=0; }; \
	grep -Eq 'sp_PtrArray \* *lv_rows' "$$tmp/r.c" || { echo "infer-test: FAIL (the caller's table did not follow the callee's return type)"; ok=0; }; \
	grep -Eq 'static (inline )?((__attribute__\(\(always_inline\)\)|SP_ALWAYS_INLINE) )?sp_int sp_F_s_mul\(sp_o?int [A-Za-z_]+, sp_o?int [A-Za-z_]+\)' "$$tmp/r.c" || { echo "infer-test: FAIL (the narrowing was not visible while the helper's parameters bound)"; grep -E 'sp_F_s_mul\(' "$$tmp/r.c" | head -1; ok=0; }; \
	$(SPINEL) test/infer/ctor_table_arg.rb -c --no-line-map -o "$$tmp/ca.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile ctor_table_arg)"; exit 1; }; \
	grep -Eq 'sp_PtrArray \* *lv_rows' "$$tmp/ca.c" || { echo "infer-test: FAIL (a table handed to a constructor lost its typed representation)"; grep -oE 'sp_[A-Za-z]+Array \* *lv_rows' "$$tmp/ca.c" | head -1; ok=0; }; \
	grep -Eq 'sp_PtrArray \* *iv_t;' "$$tmp/ca.c" || { echo "infer-test: FAIL (the ivar the constructor stored the table in stayed boxed)"; ok=0; }; \
	grep -Eq 'sp_IntArray \* *lv_row' "$$tmp/ca.c" || { echo "infer-test: FAIL (a row read out of the constructor-assigned table stayed boxed)"; ok=0; }; \
	grep -Eq 'static (inline )?((__attribute__\(\(always_inline\)\)|SP_ALWAYS_INLINE) )?sp_int sp_F_s_mul\(sp_o?int [A-Za-z_]+, sp_o?int [A-Za-z_]+\)' "$$tmp/ca.c" || { echo "infer-test: FAIL (a helper reading an element of the constructor-assigned table bound a boxed parameter)"; grep -E 'sp_F_s_mul\(' "$$tmp/ca.c" | head -1; ok=0; }; \
	grep -Eq 'sp_PtrArray \* *lv_bare' "$$tmp/ca.c" || { echo "infer-test: FAIL (a table handed to a RECEIVERLESS new(...) lost its typed representation)"; grep -oE 'sp_[A-Za-z]+Array \* *lv_bare' "$$tmp/ca.c" | head -1; ok=0; }; \
	grep -Eq 'sp_PtrArray \* *iv_u;' "$$tmp/ca.c" || { echo "infer-test: FAIL (the ivar a receiverless new(...) stored the table in stayed boxed)"; ok=0; }; \
	grep -Eq 'sp_IntArray \* *lv_urow' "$$tmp/ca.c" || { echo "infer-test: FAIL (a row read out of the receiverless-constructed table stayed boxed)"; ok=0; }; \
	$(SPINEL) test/nested_empty_rows_push_evidence.rb -c --no-line-map -o "$$tmp/nerp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (nested_empty_rows_push_evidence: -c)"; ok=0; }; \
	grep -q 'sp_PtrArray \* iv_adj;' "$$tmp/nerp.c" && grep -q 'sp_PtrArray \* lv_t = NULL;' "$$tmp/nerp.c" && grep -q 'sp_PtrArray \* lv_f = NULL;' "$$tmp/nerp.c" || { echo "infer-test: FAIL (a table of empty rows pushed only Integers or only Floats stayed boxed)"; ok=0; }; \
	for v in lv_a lv_b lv_c lv_d lv_e lv_h lv_k lv_l lv_m lv_n; do grep -q "sp_PolyArray \* $$v = NULL;" "$$tmp/nerp.c" || { echo "infer-test: FAIL (a table of empty rows whose row escapes or takes another kind narrowed: $$v)"; ok=0; }; done; \
	grep -q 'sp_PolyArray \* iv_rows;' "$$tmp/nerp.c" && grep -q 'sp_PolyArray \* iv_cells;' "$$tmp/nerp.c" || { echo "infer-test: FAIL (a table whose row a method's read value hands on narrowed)"; ok=0; }; \
	[ "$$(grep -A2 'sp_IntArray \*_t[0-9]* = sp_IntArray_new();' "$$tmp/nerp.c" | grep -c 'sp_PtrArray_push')" -ge 2 ] && [ "$$(grep -A2 'sp_FloatArray \*_t[0-9]* = sp_FloatArray_new();' "$$tmp/nerp.c" | grep -c 'sp_PtrArray_push')" -ge 1 ] || { echo "infer-test: FAIL (a narrowed table of empty rows built its rows boxed)"; ok=0; }; \
	$(SPINEL) test/super_value_read_narrows.rb -c --no-line-map -o "$$tmp/svr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile super_value_read_narrows)"; exit 1; }; \
	awk '/^struct sp_Net_s \{/,/^\}/' "$$tmp/svr.c" | grep -Fq 'sp_PtrArray * iv_b;' || { echo "infer-test: FAIL (a super in another class's initialize kept the Array a walk ending initialize answers boxed)"; ok=0; }; \
	awk '/^struct sp_Shelf_s \{/,/^\}/' "$$tmp/svr.c" | grep -Fq 'sp_PolyArray * iv_items;' || { echo "infer-test: FAIL (the Array a super whose value is used answers narrowed)"; ok=0; }; \
	$(SPINEL) test/infer/map_table_rows.rb -c --no-line-map -o "$$tmp/mtr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile map_table_rows)"; exit 1; }; \
	grep -Eq 'sp_PtrArray \* *lv_picked' "$$tmp/mtr.c" || { echo "infer-test: FAIL (a table of rows built by map lost its typed representation)"; grep -oE 'sp_[A-Za-z]+Array \* *lv_picked' "$$tmp/mtr.c" | head -1; ok=0; }; \
	grep -Eq 'sp_PtrArray \* *iv_rows;' "$$tmp/mtr.c" || { echo "infer-test: FAIL (the ivar holding a mapped table stayed boxed)"; ok=0; }; \
	grep -Eq 'sp_IntArray \* *lv_row ' "$$tmp/mtr.c" || { echo "infer-test: FAIL (a row read out of a mapped table stayed boxed)"; ok=0; }; \
	grep -Eq 'sp_PolyArray \* *lv_rows' "$$tmp/mtr.c" || { echo "infer-test: FAIL (a table mapped from a HASH must stay boxed -- its emitter cannot build a pointer array, and narrowing it stops the program running)"; grep -oE 'sp_[A-Za-z]+Array \* *lv_rows' "$$tmp/mtr.c" | head -1; ok=0; }; \
	grep -Eq 'static (inline )?((__attribute__\(\(always_inline\)\)|SP_ALWAYS_INLINE) )?sp_int sp_F_s_mul\(sp_o?int [A-Za-z_]+, sp_o?int [A-Za-z_]+\)' "$$tmp/mtr.c" || { echo "infer-test: FAIL (a helper reading an element of a mapped table bound a boxed parameter)"; grep -E 'sp_F_s_mul\(' "$$tmp/mtr.c" | head -1; ok=0; }; \
	$(SPINEL) test/map_object_block_narrows.rb -c --no-line-map -o "$$tmp/mob.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile map_object_block_narrows)"; exit 1; }; \
	grep -Eq 'sp_PtrArray \* *lv_a = NULL;' "$$tmp/mob.c" && grep -Eq 'sp_PtrArray \* *iv_cells;' "$$tmp/mob.c" || { echo "infer-test: FAIL (a map whose block answers one class built a boxed Array)"; ok=0; }; \
	for f in nexts mixed boxed from_hash; do grep -Eq "^static (inline )?((__attribute__\(\(always_inline\)\)|SP_ALWAYS_INLINE) )?sp_PolyArray \* sp_$$f\(" "$$tmp/mob.c" || { echo "infer-test: FAIL (a map with a next, two classes, a boxed tail or a Hash receiver narrowed: $$f)"; ok=0; }; done; \
	$(SPINEL) test/capture_wrap_walk_narrows.rb -c --no-line-map -o "$$tmp/cww.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile capture_wrap_walk_narrows)"; exit 1; }; \
	awk '/^struct sp_Net_s \{/,/^\}/' "$$tmp/cww.c" | grep -Fq 'sp_PtrArray * iv_output;' || { echo "infer-test: FAIL (a walk ending a capture-wrapped block whose value is thrown away kept its Array boxed)"; ok=0; }; \
	awk '/^struct sp_Mapped_s \{/,/^\}/' "$$tmp/cww.c" | grep -Fq 'sp_PolyArray * iv_output;' || { echo "infer-test: FAIL (the walk ending a capture-wrapped block whose value map reads narrowed)"; ok=0; }; \
	awk '/^struct sp_Mapped_s \{/,/^\}/' "$$tmp/cww.c" | grep -Fq 'sp_PtrArray * iv_hidden;' || { echo "infer-test: FAIL (the Array a map walks without handing it on stayed boxed)"; ok=0; }; \
	awk '/^struct sp_OuterRead_s \{/,/^\}/' "$$tmp/cww.c" | grep -Fq 'sp_PolyArray * iv_hidden;' || { echo "infer-test: FAIL (an each whose own value is read narrowed its receiver)"; ok=0; }; \
	awk '/^struct sp_OuterRead_s \{/,/^\}/' "$$tmp/cww.c" | grep -Fq 'sp_PtrArray * iv_output;' || { echo "infer-test: FAIL (the inner walk of an each whose own value is read stayed boxed)"; ok=0; }; \
	awk '/^struct sp_OwnEach_s \{/,/^\}/' "$$tmp/cww.c" | grep -Fq 'sp_PolyArray * iv_output;' || { echo "infer-test: FAIL (the walk ending the block of a program's own each narrowed)"; ok=0; }; \
	$(SPINEL) test/nested_table_iter.rb -c --no-line-map -o "$$tmp/nti.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile nested_table_iter)"; exit 1; }; \
	grep -Eq 'sp_mul\(sp_PtrArray \* *lv_a, sp_PtrArray \* *lv_b\)' "$$tmp/nti.c" || { echo "infer-test: FAIL (a nested table passed as a method argument stayed boxed)"; grep -E 'sp_mul\(' "$$tmp/nti.c" | head -1; ok=0; }; \
	grep -Eq 'sp_FloatArray \* *lv_B[0-9]*_[A-Za-z0-9_]*_bj' "$$tmp/nti.c" || { echo "infer-test: FAIL (each_with_index on that argument did not yield a float row)"; ok=0; }; \
	grep -Eq 'sp_FloatArray_o?get\(lv_B[0-9]*_[A-Za-z0-9_]*_bj,' "$$tmp/nti.c" || { echo "infer-test: FAIL (the zip read the yielded row through the poly accessor)"; ok=0; }; \
	grep -Eq 'sp_PtrArray \* *lv_c' "$$tmp/nti.c" || { echo "infer-test: FAIL (each_with_index on the result table left it boxed)"; ok=0; }; \
	grep -Eq 'sp_FloatArray \* *lv_B[0-9]*_[A-Za-z0-9_]*_ci' "$$tmp/nti.c" || { echo "infer-test: FAIL (each_with_index on the result table did not yield a float row)"; ok=0; }; \
	grep -Eq 'sp_PtrArray \* *lv_other' "$$tmp/nti.c" || { echo "infer-test: FAIL (a nested table passed as zip'\''s other operand stayed boxed)"; ok=0; }; \
	grep -Eq 'sp_IntArray \* *lv_B[0-9]*_[A-Za-z0-9_]*_o' "$$tmp/nti.c" || { echo "infer-test: FAIL (zip did not yield an int row from that operand)"; ok=0; }; \
	grep -q 'sp_poly_arr_get' "$$tmp/nti.c" && grep -v -E 'lv_B[0-9]+_[A-Za-z0-9_]+_[abc] = sp_poly_arr_get\(' "$$tmp/nti.c" | grep -q 'sp_poly_arr_get' && { echo "infer-test: FAIL (a nested-table iterator still read through sp_poly_arr_get)"; ok=0; }; \
	grep -Eq 'sp_PtrArray \* *lv_rows' "$$tmp/nti.c" || { echo "infer-test: FAIL (the int table walked by each lost its typed representation)"; ok=0; }; \
	grep -Eq 'sp_PtrArray \* *lv_frows' "$$tmp/nti.c" || { echo "infer-test: FAIL (the float table walked by each lost its typed representation)"; ok=0; }; \
	grep -Eq 'lv_B[0-9]+_[A-Za-z0-9_]+_[abc] = sp_PtrArray_get' "$$tmp/nti.c" && { echo "infer-test: FAIL (a row pointer was assigned to a parameter of a split block)"; ok=0; }; \
	$(SPINEL) test/infer/nested_row_poly_param.rb -c --no-line-map -o "$$tmp/nrp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile nested_row_poly_param)"; exit 1; }; \
	grep -Eq 'lv_B[0-9]*_[A-Za-z0-9_]*_r = sp_box_nullable_obj\(\(void \*\)\((sp_PtrArray_get\(lv_rows,|lv_P_B[0-9]*_[A-Za-z0-9_]*_r\))' "$$tmp/nrp.c" || { echo "infer-test: FAIL (a boxed block parameter over a nested table was not given the row pointer)"; ok=0; }; \
	grep -q 'lv_r = sp_PtrArray_get' "$$tmp/nrp.c" && { echo "infer-test: FAIL (a void * row was assigned straight into the boxed parameter)"; ok=0; }; \
	$(SPINEL) test/infer/generator_element_cycle.rb -c --no-line-map -o "$$tmp/g.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile generator_element_cycle)"; exit 1; }; \
	grep -Eq 'static (inline )?((__attribute__\(\(always_inline\)\)|SP_ALWAYS_INLINE) )?sp_int sp_F_s_add\(sp_o?int [A-Za-z_]+, sp_o?int [A-Za-z_]+\)' "$$tmp/g.c" || { echo "infer-test: FAIL (a generator whose element feeds back into its own operands latched a poly array)"; grep -E 'sp_F_s_add\(' "$$tmp/g.c" | head -1; ok=0; }; \
	grep -Eq 'static (inline )?((__attribute__\(\(always_inline\)\)|SP_ALWAYS_INLINE) )?sp_IntArray \* *sp_E_s_add\(sp_IntArray \*' "$$tmp/g.c" || { echo "infer-test: FAIL (the extension-field add did not settle on the Integer array)"; grep -E 'sp_E_s_add\(' "$$tmp/g.c" | head -1; ok=0; }; \
	$(SPINEL) test/infer/hash_new_method_value.rb -c --no-line-map -o "$$tmp/hn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile hash_new_method_value)"; exit 1; }; \
	grep -Eq 'sp_StrStrHash \* *lv_s' "$$tmp/hn.c" || { echo "infer-test: FAIL (a returned Hash.new lost the variant its caller narrowed it to)"; grep -oE 'sp_[A-Za-z]+Hash \* *lv_s' "$$tmp/hn.c" | head -1; ok=0; }; \
	grep -Eq 'sp_StrIntHash \* *lv_i' "$$tmp/hn.c" || { echo "infer-test: FAIL (a returned Hash.new lost its narrowed value type)"; grep -oE 'sp_[A-Za-z]+Hash \* *lv_i' "$$tmp/hn.c" | head -1; ok=0; }; \
	grep -Eq 'sp_PolyPolyHash \* *sp_free_hash' "$$tmp/hn.c" || { echo "infer-test: FAIL (a returned Hash.new that nothing narrows lost the widest variant)"; ok=0; }; \
	$(SPINEL) test/infer/method_capture_dispatch_int.rb -c --no-line-map -o "$$tmp/mcd.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile method_capture_dispatch_int)"; exit 1; }; \
	grep -Eq 'sp_Bus_poke_ram\(sp_Bus \*self, sp_int lv_addr, sp_int lv_data\)' "$$tmp/mcd.c" || { echo "infer-test: FAIL (a captured method called only with Integers through a dispatch table lost its sp_int parameters)"; grep -E 'sp_Bus_poke_ram\(' "$$tmp/mcd.c" | head -1; ok=0; }; \
	if $(SPINEL) test/infer/method_capture_container_int.rb -c --no-line-map -o "$$tmp/mci.c" >/dev/null 2>&1; then \
	grep -Eq 'sp_int sp_Counter_add\(sp_Counter \*self, sp_int lv_amount\)' "$$tmp/mci.c" || { echo "infer-test: FAIL (a captured method a direct call typed Integer, handed only Integers the compiler names through a container, lost its sp_int parameter or return)"; grep -E 'sp_Counter_add\(' "$$tmp/mci.c" | head -1; ok=0; }; \
	else echo "infer-test: FAIL (compile method_capture_container_int)"; ok=0; fi; \
	if $(SPINEL) test/infer/method_capture_same_name_uncaptured.rb -c --no-line-map -o "$$tmp/msn.c" >/dev/null 2>&1; then \
	grep -Eq 'sp_int sp_Kept_echo\(sp_Kept \*self, sp_int lv_value\)' "$$tmp/msn.c" && grep -Eq 'sp_int sp_Item_echo\(sp_Item \*self, sp_int lv_value\)' "$$tmp/msn.c" && grep -Eq 'sp_int sp_Shape_s_echo\(sp_int lv_value\)' "$$tmp/msn.c" || { echo "infer-test: FAIL (a method nothing captures lost its sp_int lane to a boxed argument meant for a captured method of the same name)"; grep -E 'sp_(Kept|Item|Shape_s)_echo\(' "$$tmp/msn.c" | head -3; ok=0; }; \
	grep -Eq 'sp_Captured_echo\(sp_Captured \*self, sp_RbVal lv_value\)' "$$tmp/msn.c" || { echo "infer-test: FAIL (a captured method a container call hands a boxed argument kept the parameter its direct call typed)"; ok=0; }; \
	else echo "infer-test: FAIL (compile method_capture_same_name_uncaptured)"; ok=0; fi; \
	if $(SPINEL) test/infer/method_capture_other_callee_int.rb -c --no-line-map -o "$$tmp/moc.c" >/dev/null 2>&1; then \
	grep -Eq 'sp_int sp_Policy_s_check\(sp_int lv_value\)' "$$tmp/moc.c" && grep -Eq 'sp_int sp_Third_s_pass\(sp_int lv_value\)' "$$tmp/moc.c" || { echo "infer-test: FAIL (a captured method lost its sp_int lane to a boxed argument of a call that cannot run it: a class own call, an index, or a Method local written other methods)"; grep -E 'sp_(Policy_s_check|Third_s_pass)\(' "$$tmp/moc.c" | head -2; ok=0; }; \
	else echo "infer-test: FAIL (compile method_capture_other_callee_int)"; ok=0; fi; \
	if $(SPINEL) test/infer/method_capture_arity_int.rb -c --no-line-map -o "$$tmp/mar.c" >/dev/null 2>&1; then \
	grep -Eq 'sp_int sp_Pair_s_sum\(sp_int lv_a, sp_int lv_b\)' "$$tmp/mar.c" || { echo "infer-test: FAIL (a captured method of two parameters lost its sp_int lane to a one-argument call that cannot enter it)"; grep -E 'sp_Pair_s_sum\(' "$$tmp/mar.c" | head -1; ok=0; }; \
	else echo "infer-test: FAIL (compile method_capture_arity_int)"; ok=0; fi; \
	if $(SPINEL) test/method_capture_boxed_arg_hash_param.rb -c --no-line-map -o "$$tmp/mhp.c" >/dev/null 2>"$$tmp/mhp.err"; then \
	! grep -q 'did not converge' "$$tmp/mhp.err" && grep -Eq 'sp_put\(sp_RbVal lv_hash\)' "$$tmp/mhp.c" || { echo "infer-test: FAIL (a captured method's Hash parameter that a Method call hands a boxed argument was narrowed and boxed again every round, or ended narrowed)"; ok=0; }; \
	else echo "infer-test: FAIL (compile method_capture_boxed_arg_hash_param)"; ok=0; fi; \
	$(SPINEL) test/builtin_reopen_yield_tap.rb -c --no-line-map -o "$$tmp/ryt.c" >/dev/null 2>"$$tmp/ryt.err" || { echo "infer-test: FAIL (compile builtin_reopen_yield_tap)"; ok=0; }; \
	! grep -q 'did not converge' "$$tmp/ryt.err" || { echo "infer-test: FAIL (a tap or then of a String, Symbol, Float or Range reopen typed its block parameter as the receiver and as the method's yield on alternate rounds: the fixpoint ran to its cap)"; ok=0; }; \
	SP_FIXPOINT_LOG=1 $(SPINEL) test/infer/mutator_rebind_in_proc_converges.rb -c --no-line-map -o "$$tmp/mrr.c" >/dev/null 2>"$$tmp/mrr.err" || { echo "infer-test: FAIL (compile mutator_rebind_in_proc_converges)"; ok=0; }; \
	! grep -q 'did not converge' "$$tmp/mrr.err" || { echo "infer-test: FAIL (a String mutator's receiver snapshot inside a proc was rebound to a fresh snapshot every round: the fixpoint ran to its cap)"; ok=0; }; \
	$(SPINEL) test/infer/when_boxed_keeps_capture_typed.rb -c --no-line-map -o "$$tmp/wbk.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile when_boxed_keeps_capture_typed)"; ok=0; }; \
	grep -q 'sp_int sp_sq(sp_int lv_x)' "$$tmp/wbk.c" || { echo "infer-test: FAIL (a boxed when operand widened a Method capture held in a Method local and only called: sq's parameter went boxed)"; ok=0; }; \
	$(SPINEL) test/infer/dead_constructor_no_arm.rb -c --no-line-map -o "$$tmp/dc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile dead_constructor_no_arm)"; exit 1; }; \
	grep -q 'sp_poly_add' "$$tmp/dc.c" && { echo "infer-test: FAIL (a class constructed only in dead code widened a poly receiver's field read to poly)"; ok=0; }; \
	grep -Eq '(sp_int_add\(|sp_o?int _t[0-9]+ = )\(\{ sp_RbVal _t[0-9]+ = lv_d; sp_o?int _t[0-9]+ = (0|sp_oint_nil\(\)); switch' "$$tmp/dc.c" || { echo "infer-test: FAIL (the field read of a boxed receiver did not stay an int switch, or its receiver is rooted for an arm that cannot run)"; ok=0; }; \
	$(SPINEL) test/infer/folded_arm_reads_not_nil.rb -c --no-line-map -o "$$tmp/fan.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile folded_arm_reads_not_nil)"; exit 1; }; \
	! grep -q 'sp_nomethod_msg(' "$$tmp/fan.c" || { echo "infer-test: FAIL (a read in an arm a fold blanked made a local that cannot be nil test for nil)"; grep -o 'sp_nomethod_msg("[^"]*"' "$$tmp/fan.c" | sort -u; ok=0; }; \
	rounds=$$(SP_FIXPOINT_LOG=1 $(SPINEL) test/infer/fixpoint_converges.rb -c --no-line-map -o "$$tmp/fp.c" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count -- SP_FIXPOINT_LOG gone?)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] || { echo "infer-test: FAIL (the inference fixpoint ran to its $$rounds-round cap: it stopped mid-oscillation, and where it stops decides which typing is emitted)"; ok=0; };; \
	esac; \
	rounds=$$(SP_FIXPOINT_LOG=1 $(SPINEL) test/dynamic_send_name_conversion_converges.rb -c --no-line-map -o "$$tmp/dnc.c" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for dynamic_send_name_conversion_converges)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] || { echo "infer-test: FAIL (a send's to_sym was split on method_missing and the send lowered again every round: the fixpoint ran to its cap)"; ok=0; };; \
	esac; \
	rounds=$$(SP_FIXPOINT_LOG=1 $(SPINEL) test/infer/module_ivar_object_array_converges.rb -c --no-line-map -o "$$tmp/mio.c" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for module_ivar_object_array_converges)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] || { echo "infer-test: FAIL (a module's ivar write widened the includer's narrowed object array every round: the fixpoint ran to its cap)"; ok=0; };; \
	esac; \
	rounds=$$(SP_FIXPOINT_LOG=1 $(SPINEL) test/infer/const_array_new_object_table_converges.rb -c --no-line-map -o "$$tmp/cao.c" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for const_array_new_object_table_converges)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] || { echo "infer-test: FAIL (a constant written Array.new(n) { Obj.new } was widened back to the general Array every round: the fixpoint ran to its cap)"; ok=0; };; \
	esac; \
	rounds=$$(SP_FIXPOINT_LOG=1 $(SPINEL) test/infer/const_row_table_push_converges.rb -c --no-line-map -o "$$tmp/crp.c" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for const_row_table_push_converges)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] || { echo "infer-test: FAIL (a push into a constant table of Integer or Float rows widened it to the general Array every round: the fixpoint ran to its cap)"; ok=0; };; \
	esac; \
	$(SPINEL) test/mm_writer_hold_declined.rb -c --no-line-map -o "$$tmp/mwh.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile mm_writer_hold_declined)"; ok=0; }; \
	! grep -Eq 'lv___mm_v([0-9]+) = \(\{[^;]*lv___mm_v\1 = ' "$$tmp/mwh.c" || { echo "infer-test: FAIL (a method_missing writer's value was held again on each run of the pass, nesting the hold)"; ok=0; }; \
	$(SPINEL) test/infer/module_source_call_binds_nothing.rb -c --no-line-map -o "$$tmp/msc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile module_source_call_binds_nothing)"; exit 1; }; \
	grep -Eq 'sp_int sp_Seq_output\(sp_Seq \*self, sp_int lv_col, sp_int lv_shift\)' "$$tmp/msc.c" && grep -Eq 'sp_int sp_Port_output\(sp_Port \*self, sp_int lv_port, sp_int lv_value\)' "$$tmp/msc.c" || { echo "infer-test: FAIL (a call in a module method an include copied away boxed the parameters of every method of its name)"; grep -E 'sp_(Seq|Port)_output\(' "$$tmp/msc.c" | head -2; ok=0; }; \
	$(SPINEL) test/infer/poly_candidate_arity.rb -c --no-line-map -o "$$tmp/pca.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile poly_candidate_arity)"; exit 1; }; \
	grep -Eq 'sp_int sp_Seq_output\(sp_Seq \*self, sp_int lv_col, sp_int lv_shift\)' "$$tmp/pca.c" || { echo "infer-test: FAIL (a call on an untyped receiver bound a method of its name that cannot take its argument count)"; grep -E 'sp_Seq_output\(' "$$tmp/pca.c" | head -1; ok=0; }; \
	calls=$$($(SPINEL) test/infer/renarrow_reset_return_cycle.rb --timing -c --no-line-map -o "$$tmp/rrc.c" 2>&1 | sed -n 's/^spinel-timing: pass=infer_param_types ms=[0-9.]* calls=\([0-9]*\).*/\1/p'); \
	case "$$calls" in ''|*[!0-9]*) echo "infer-test: FAIL (no infer_param_types call count for renarrow_reset_return_cycle)"; ok=0;; \
	  *) [ "$$calls" -lt 32 ] || { echo "infer-test: FAIL (the re-narrow loop ran $$calls binds: a reset return re-derived every iteration kept its fixed-cycle exit from firing)"; ok=0; };; \
	esac; \
	rounds=$$(SP_FIXPOINT_LOG=1 $(SPINEL) test/infer/default_empty_array_object_rows.rb -c --no-line-map -o "$$tmp/dea.c" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for default_empty_array_object_rows)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] || { echo "infer-test: FAIL (an empty [] default widened an object-array parameter every round: the fixpoint ran to its cap)"; ok=0; };; \
	esac; \
	rounds=$$(SP_FIXPOINT_LOG=1 $(SPINEL) test/default_object_array_param_converges.rb -c --no-line-map -o "$$tmp/doa.c" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for default_object_array_param_converges)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] || { echo "infer-test: FAIL (a [Info.new] default joined its poly array into an object-array parameter every round: the fixpoint ran to its cap)"; ok=0; };; \
	esac; \
	rounds=$$(SP_FIXPOINT_LOG=1 $(SPINEL) test/class_value_new_object_array_param_converges.rb -c --no-line-map -o "$$tmp/cvn.c" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for class_value_new_object_array_param_converges)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] || { echo "infer-test: FAIL (a new on a Class value joined its argument into an object-array parameter of an initialize every round: the fixpoint ran to its cap)"; ok=0; };; \
	esac; \
	rounds=$$(SP_FIXPOINT_LOG=1 $(SPINEL) test/infer/reopen_implicit_self_converges.rb -c --no-line-map -o "$$tmp/ris.c" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for reopen_implicit_self_converges)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] || { echo "infer-test: FAIL (a bare call in a Time reopen was tried on a new self node every round, and the types moved: the fixpoint ran to its cap)"; ok=0; };; \
	esac; \
	rounds=$$(SP_FIXPOINT_LOG=1 $(SPINEL) test/infer/nested_array_boxed_row_converges.rb -c --no-line-map -o "$$tmp/nab.c" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for nested_array_boxed_row_converges)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] || { echo "infer-test: FAIL (a table of Integer rows given a boxed row: the narrowing restored its own rejected pin, the write pass re-asserted it, and the fixpoint ran to its cap)"; ok=0; };; \
	esac; \
	rounds=$$(SP_FIXPOINT_LOG=1 $(SPINEL) test/infer/self_feeding_write_converges.rb -c --no-line-map -o "$$tmp/sfw.c" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for self_feeding_write_converges)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] || { echo "infer-test: FAIL (a local written from a call on itself widened and narrowed every other round: the fixpoint ran to its cap)"; ok=0; };; \
	esac; \
	$(SPINEL) test/tail_builtin_unbound_arg_narrows.rb -c --no-line-map -o "$$tmp/tbu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (tail_builtin_unbound_arg_narrows: -c)"; ok=0; }; \
	for m in sp_step sp_acc sp_Power_mul; do grep -qE "^static [^(]*\b$$m\([^)]*sp_FloatArray \* lv_u" "$$tmp/tbu.c" || { echo "infer-test: FAIL (a builtin's call on an argument no call had bound yet typed its method's return boxed, and a loop through it stayed boxed: $$m)"; ok=0; }; done; \
	rounds=$$(SP_FIXPOINT_LOG=1 $(SPINEL) test/infer/builder_param_write_converges.rb -c --no-line-map -o "$$tmp/bpw.c" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for builder_param_write_converges)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] || { echo "infer-test: FAIL (a builder block parameter's prepended write, numbered after the body, fed its reads a round late: the fixpoint ran to its cap)"; ok=0; };; \
	esac; \
	rounds=$$(SP_FIXPOINT_LOG=1 $(SPINEL) test/infer/index_op_write_temp_converges.rb -c --no-line-map -o "$$tmp/iow.c" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for index_op_write_temp_converges)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] || { echo "infer-test: FAIL (an index op-write spelled as temp writes read its temps still reset every other round: the fixpoint ran to its cap)"; ok=0; };; \
	esac; \
	$(SPINEL) test/infer/inline_force_fanout.rb -c --no-line-map -o "$$tmp/iff.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile inline_force_fanout)"; exit 1; }; \
	grep -q 'SP_ALWAYS_INLINE [^(]* sp_f4(' "$$tmp/iff.c" && { echo "infer-test: FAIL (forced inlining copied a small-method chain past the size budget)"; ok=0; }; \
	$(SPINEL) test/infer/block_kept_through_or.rb -c --no-line-map -o "$$tmp/bko.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile block_kept_through_or)"; exit 1; }; \
	grep -q 'sp_RbVal lv_B[0-9]*_[A-Za-z0-9_]*_okaa' "$$tmp/bko.c" || { echo "infer-test: FAIL (a block kept through the left of a || did not widen its parameters)"; ok=0; }; \
	grep -q 'sp_int lv_B[0-9]*_[A-Za-z0-9_]*_alaa' "$$tmp/bko.c" || { echo "infer-test: FAIL (the left of an && widened a block parameter it does not let go)"; ok=0; }; \
	grep -q 'sp_int lv_B[0-9]*_[A-Za-z0-9_]*_opaa' "$$tmp/bko.c" || { echo "infer-test: FAIL (a || a predicate reads widened a block parameter it does not let go)"; ok=0; }; \
	grep -q 'sp_int lv_B[0-9]*_[A-Za-z0-9_]*_onaa' "$$tmp/bko.c" || { echo "infer-test: FAIL (a || nested in the left of an && widened a block parameter it does not let go)"; ok=0; }; \
	grep -q 'sp_int lv_B[0-9]*_[A-Za-z0-9_]*_oraa' "$$tmp/bko.c" || { echo "infer-test: FAIL (the right of a || a predicate reads widened a block parameter it does not let go)"; ok=0; }; \
	grep -q 'sp_RbVal lv_B[0-9]*_[A-Za-z0-9_]*_orkaa' "$$tmp/bko.c" || { echo "infer-test: FAIL (a block kept through the right of a parenthesized || did not widen its parameters)"; ok=0; }; \
	$(SPINEL) test/infer/yield_splat_int_params.rb -c --no-line-map -o "$$tmp/ysi.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile yield_splat_int_params)"; exit 1; }; \
	for m in 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_e = ' 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_f = ' 'sp_int_mul(sp_oint_val(lv_B[0-9]*_[A-Za-z0-9_]*_e, "\*"), sp_oint_opnd(lv_B[0-9]*_[A-Za-z0-9_]*_f))'; do \
	  grep -q "$$m" "$$tmp/ysi.c" || { echo "infer-test: FAIL (yield(*xs) of an Integer array left a block parameter boxed: $$m)"; ok=0; }; \
	done; \
	grep -q 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_a = ' "$$tmp/ysi.c" && grep -q 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_b = ' "$$tmp/ysi.c" || { echo "infer-test: FAIL (a yield(*xs) reached before xs is typed boxed its block parameters for good)"; ok=0; }; \
	grep -q 'sp_box_oint(lv_B[0-9]*_[A-Za-z0-9_]*_h)' "$$tmp/ysi.c" || { echo "infer-test: FAIL (a block parameter yield(*xs) may leave without a value is not marked nullable)"; ok=0; }; \
	grep -q 'sp_box_int(lv_B[0-9]*_[A-Za-z0-9_]*_d)' "$$tmp/ysi.c" || { echo "infer-test: FAIL (the parameters of yield(*[i, i + 1]) test for a nil they cannot hold)"; ok=0; }; \
	$(SPINEL) test/infer/yield_nil_int_params.rb -c --no-line-map -o "$$tmp/yni.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile yield_nil_int_params)"; exit 1; }; \
	for m in 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_a = ' 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_d = ' 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_f = ' 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_g = '; do \
	  grep -q "$$m" "$$tmp/yni.c" || { echo "infer-test: FAIL (a block parameter bound an Integer and nil is boxed: $$m)"; ok=0; }; \
	done; \
	grep -q 'lv_B[0-9]*_[A-Za-z0-9_]*_a = sp_oint_nil();' "$$tmp/yni.c" && grep -q 'lv_B[0-9]*_[A-Za-z0-9_]*_f = sp_oint_nil();' "$$tmp/yni.c" || { echo "infer-test: FAIL (a nil yielded into an Integer block parameter is not its sentinel)"; ok=0; }; \
	grep -q 'lv_B[0-9]*_[A-Za-z0-9_]*_d = (1 < .*sp_unbox_oint(' "$$tmp/yni.c" || { echo "infer-test: FAIL (a nil element of yield(*[i, nil]) is not unboxed to the sentinel)"; ok=0; }; \
	grep -q 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_g = (argc > 0) ? (_sp_proc_poly_args\[0\].tag == SP_TAG_NIL ? sp_oint_nil() : sp_oint_of(args\[0\]))' "$$tmp/yni.c" || { echo "infer-test: FAIL (a proc prologue reads a nil argument as 0)"; ok=0; }; \
	$(SPINEL) test/infer/yield_nil_float_params.rb -c --no-line-map -o "$$tmp/ynf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile yield_nil_float_params)"; exit 1; }; \
	for m in 'sp_ofloat lv_B[0-9]*_[A-Za-z0-9_]*_a = ' 'sp_ofloat lv_B[0-9]*_[A-Za-z0-9_]*_b = ' 'sp_ofloat lv_B[0-9]*_[A-Za-z0-9_]*_c = ' 'sp_ofloat lv_B[0-9]*_[A-Za-z0-9_]*_g = ' 'sp_ofloat lv_B[0-9]*_[A-Za-z0-9_]*_k = ' 'sp_ofloat lv_B[0-9]*_[A-Za-z0-9_]*_m = '; do \
	  grep -q "$$m" "$$tmp/ynf.c" || { echo "infer-test: FAIL (a Float block parameter bound nothing or nil is boxed: $$m)"; ok=0; }; \
	done; \
	grep -q 'sp_box_ofloat(lv_B[0-9]*_[A-Za-z0-9_]*_f)' "$$tmp/ynf.c" || { echo "infer-test: FAIL (a Float block parameter yield(*xs) may leave without a value is not marked nullable)"; ok=0; }; \
	grep -q 'lv_B[0-9]*_[A-Za-z0-9_]*_c = sp_ofloat_nil();' "$$tmp/ynf.c" && grep -q 'lv_B[0-9]*_[A-Za-z0-9_]*_k = sp_ofloat_nil();' "$$tmp/ynf.c" || { echo "infer-test: FAIL (a nil yielded into a Float block parameter is not its sentinel)"; ok=0; }; \
	grep -q 'lv_B[0-9]*_[A-Za-z0-9_]*_g = (1 < .*sp_unbox_ofloat(' "$$tmp/ynf.c" || { echo "infer-test: FAIL (a nil element of yield(*[x, nil]) is not unboxed to the Float sentinel)"; ok=0; }; \
	grep -q 'sp_ofloat lv_B[0-9]*_[A-Za-z0-9_]*_m = (argc > 0) ? sp_unbox_ofloat(_sp_proc_poly_args\[0\])' "$$tmp/ynf.c" || { echo "infer-test: FAIL (a proc prologue reads a nil Float argument as 0.0)"; ok=0; }; \
	$(SPINEL) test/infer/yield_splat_rows_sure.rb -c --no-line-map -o "$$tmp/ysr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile yield_splat_rows_sure)"; exit 1; }; \
	for m in 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_a = ' 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_b = ' 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_c = ' 'sp_int_mul(sp_oint_val(lv_B[0-9]*_[A-Za-z0-9_]*_b, "\*"), sp_oint_opnd(lv_B[0-9]*_[A-Za-z0-9_]*_c))'; do \
	  grep -q "$$m" "$$tmp/ysr.c" || { echo "infer-test: FAIL (yield(*row) of an Integer table's row left a block parameter boxed: $$m)"; ok=0; }; \
	done; \
	grep -q 'sp_box_oint(lv_B[0-9]*_[A-Za-z0-9_]*_d)' "$$tmp/ysr.c" || { echo "infer-test: FAIL (a block parameter a short row may leave without a value is not marked nullable)"; ok=0; }; \
	grep -q 'lv_B[0-9]*_[A-Za-z0-9_]*_g = _t[0-9]*->data\[_t[0-9]*->start+0\];' "$$tmp/ysr.c" && grep -q 'lv_B[0-9]*_[A-Za-z0-9_]*_h = _t[0-9]*->data\[_t[0-9]*->start+1\];' "$$tmp/ysr.c" || { echo "infer-test: FAIL (yield(*pair) of a literal local no one changes tests a length it cannot lack)"; ok=0; }; \
	grep -q 'sp_int_mul(lv_B[0-9]*_[A-Za-z0-9_]*_g, lv_B[0-9]*_[A-Za-z0-9_]*_h)' "$$tmp/ysr.c" && grep -q 'sp_box_int(lv_B[0-9]*_[A-Za-z0-9_]*_g)' "$$tmp/ysr.c" || { echo "infer-test: FAIL (yield(*pair) of a literal local no one changes binds a nil it cannot hold)"; ok=0; }; \
	$(SPINEL) test/infer/array_nil_flag_plain_store.rb -c --no-line-map -o "$$tmp/anf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_nil_flag_plain_store: -c)"; ok=0; }; \
	! grep -q 'sp_IntArray_set_nilable(lv_a, \|sp_IntArray_push_nilable(lv_b, \|sp_FloatArray_set_nilable(lv_f, ' "$$tmp/anf.c" && grep -q '\] = _t[0-9]*; else sp_IntArray_set(lv_a, ' "$$tmp/anf.c" && grep -q 'sp_IntArray_push(lv_b, ' "$$tmp/anf.c" && grep -q 'sp_FloatArray_set(lv_f, ' "$$tmp/anf.c" || { echo "infer-test: FAIL (a loop storing numbers into a typed array took the nil-flag-setting store)"; ok=0; }; \
	grep -q 'sp_IntArray_push_nilable(lv_c, sp_IntArray_oget(lv_a, ' "$$tmp/anf.c" && grep -q 'sp_IntArray_push_nilable(lv_q, sp_IntArray_pop_o(lv_b))' "$$tmp/anf.c" && grep -q 'sp_IntArray_push(_t[0-9]*, self->iv_v)\|sp_IntArray_push(lv_out, self\(->\|\.\)iv_v)' "$$tmp/anf.c" || { echo "infer-test: FAIL (copying an element or an ivar into a typed array took the nil-flag-setting store)"; ok=0; }; \
	grep -q 'sp_IntArray_sum(sp_IntArray_nil_sum_if_flagged(lv_a, 0), 0)' "$$tmp/anf.c" && grep -q 'sp_IntArray_max_o(sp_IntArray_nil_cmp_if_flagged(lv_b))' "$$tmp/anf.c" || { echo "infer-test: FAIL (a whole-array sum or max does not ask the nil flag)"; ok=0; }; \
	grep -q 'sp_IntArray_sum(sp_IntArray_nil_sum_if_flagged(lv_m, 0), 0)' "$$tmp/anf.c" || { echo "infer-test: FAIL (the sum of an array that can hold nil does not ask its nil bitmap)"; ok=0; }; \
	$(SPINEL) test/infer/nil_narrowing_reads.rb -c --no-line-map -o "$$tmp/nnr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (nil_narrowing_reads: -c)"; ok=0; }; \
	grep -q 'if ((lv_w.v > 2LL))' "$$tmp/nnr.c" && grep -q 'if ((lv_v > lv_k))' "$$tmp/nnr.c" || { echo "infer-test: FAIL (a read a guard or an in-bounds index proves non-nil still tests for nil)"; ok=0; }; \
	grep -q '_t[0-9]*_r = lv_best.v; _t[0-9]* > _t[0-9]*_r; })' "$$tmp/nnr.c" && grep -q '_t[0-9]*_r = lv_lo.v; _t[0-9]* < _t[0-9]*_r; })' "$$tmp/nnr.c" || { echo "infer-test: FAIL (a narrowed read of a nilable local does not keep the other operand's half of the test)"; ok=0; }; \
	grep -q 'sp_int _t[0-9]* = sp_oint_val(lv_gv, ">"), _t[0-9]*_r = 0LL;' "$$tmp/nnr.c" || { echo "infer-test: FAIL (an in-bounds read of an array a write past the end can leave a nil in lost its test)"; ok=0; }; \
	$(SPINEL) test/infer/nil_narrowing_operands.rb -c --no-line-map -o "$$tmp/nno.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (nil_narrowing_operands: -c)"; ok=0; }; \
	grep -q 'lv_s = (lv_a.v > 1LL);' "$$tmp/nno.c" || { echo "infer-test: FAIL (a local an Integer operator took still tests for nil)"; ok=0; }; \
	grep -q 'sp_int _t[0-9]* = sp_oint_val(lv_b, ">"), _t[0-9]*_r = 1LL;' "$$tmp/nno.c" || { echo "infer-test: FAIL (a local after == lost its nil test)"; ok=0; }; \
	$(SPINEL) test/gc_root_hoisted_arg_once.rb -c --no-line-map -o "$$tmp/rha.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (gc_root_hoisted_arg_once: -c)"; ok=0; }; \
	awk '/ sp_make_tree\(sp_int lv_depth\) \{/,/^}/' "$$tmp/rha.c" > "$$tmp/rha_mt.c"; \
	grep -q 'sp_make_tree(' "$$tmp/rha_mt.c" && ! grep -Eq '_gcf\.v\[[0-9]+\] = _gcf\.v\[[0-9]+\];|_t[0-9]+ = _t[0-9]+;' "$$tmp/rha_mt.c" || { echo "infer-test: FAIL (an argument the call hoisted into a rooted temp is copied into a second rooted one)"; ok=0; }; \
	$(SPINEL) test/block_on_user_call_receiver_once.rb -c --no-line-map -o "$$tmp/bur.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (block_on_user_call_receiver_once: -c)"; ok=0; }; \
	n=$$(grep -Ec '^static .* _proc_[A-Za-z0-9_]+\(.*\{$$' "$$tmp/bur.c"); [ "$$n" -eq 2 ] || { echo "infer-test: FAIL (a block on a call-valued receiver of a user class left a dead copy of its proc: $$n proc functions, want 2)"; ok=0; }; \
	$(SPINEL) test/poll_dynamic_call_reacher.rb -c --no-line-map -o "$$tmp/pdc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (poll_dynamic_call_reacher: -c)"; ok=0; }; \
	awk '/^[a-z].* sp_Device_peek\(.*\{$$/,/^}/' "$$tmp/pdc.c" | grep -q 'sp_sig_poll_raise()' && awk '/^[a-z].* sp_Bus_sum\(.*\{$$/,/^}/' "$$tmp/pdc.c" | grep -q 'sp_sig_poll_raise()' || { echo "infer-test: FAIL (a method making a proc's call, or the caller of a yielder making one, does not poll at its entry)"; ok=0; }; \
	awk '/^[a-z].* sp_Bus_read\(.*\{$$/,/^}/' "$$tmp/pdc.c" | grep -q 'sp_sig_poll_raise()' && { echo "infer-test: FAIL (a method that only reaches a proc's call polls at its entry)"; ok=0; }; \
	$(SPINEL) test/included_hook_copy_calls_class_method.rb -c --no-line-map -o "$$tmp/ihc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (included_hook_copy_calls_class_method: -c)"; ok=0; }; \
	! grep -q '_s_record_entry(' "$$tmp/ihc.c" && grep -q 'sp_Order_s_record(sp_sym lv_event)' "$$tmp/ihc.c" || { echo "infer-test: FAIL (a call in a method an include copied away made a version entry that no copy calls, and widened the method it arms)"; ok=0; }; \
	if [ "$(FFI_AVAILABLE)" = yes ]; then \
	  $(SPINEL) --dump-repr packages/fiddle/test/fiddle_importer.rb > "$$tmp/fi.repr" 2>/dev/null || { echo "infer-test: FAIL (fiddle_importer)"; ok=0; }; \
	  for cls in Importer LibC Bad; do \
	    grep -Fq "ivar $$cls @func_map: ptr ty=str_poly_hash" "$$tmp/fi.repr" || { echo "infer-test: FAIL (Fiddle $$cls function table lost its String-keyed Hash)"; ok=0; }; \
	  done; \
	  grep -Fq 'local LibC.__ffi_call(extend) fns: ptr ty=str_poly_hash' "$$tmp/fi.repr" || { echo "infer-test: FAIL (Fiddle function-table read became boxed)"; ok=0; }; \
	fi; \
	$(SPINEL) test/object_array_sort_by.rb -c --no-line-map -o "$$tmp/oas.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile object_array_sort_by)"; ok=0; }; \
	awk '/^struct sp_Store_s \{/,/^\}/' "$$tmp/oas.c" | grep -Fq 'sp_PtrArray * iv_items;' || { echo "infer-test: FAIL (a sort_by or a sort with a comparator kept an Array of one class boxed)"; ok=0; }; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "infer-test: pass (2 of 2)"; else exit 1; fi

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
	@tmp=$$(mktemp -d /tmp/spinel-collect.XXXXXX); ok=1; \
	src=test/collect/gap_inside_capturing_proc.rb; \
	SP_COLLECT_ERRORS=1 $(SPINEL) "$$src" -c --no-line-map -o "$$tmp/g.c" >"$$tmp/g.err" 2>&1; rc=$$?; \
	if [ $$rc -ne 0 ]; then echo "collect-errors-test: FAIL (rc=$$rc; a unit abandoned by the longjmp left a global pointing into its dead frame)"; sed -n 1,3p "$$tmp/g.err"; rm -rf "$$tmp"; exit 1; fi; \
	grep -q 'unsupported class variable read' "$$tmp/g.err" || { echo "collect-errors-test: FAIL (the gap was not reported at all, so nothing was recovered from)"; ok=0; }; \
	sed -n '/^static inline .* sp_b(.* lv_scheme) {/,/^}/p' "$$tmp/g.c" >"$$tmp/b.c"; \
	[ -s "$$tmp/b.c" ] || { echo "collect-errors-test: FAIL (the unit after the abandoned one was not emitted)"; ok=0; }; \
	grep -q 'return ' "$$tmp/b.c" || { echo "collect-errors-test: FAIL (the unit after the abandoned one lost its return)"; ok=0; }; \
	! grep -q '_sp_proc_poly_ret' "$$tmp/b.c" || { echo "collect-errors-test: FAIL (a plain method inherited the abandoned proc's return funnel)"; ok=0; }; \
	! grep -q '_cap)->c_x' "$$tmp/b.c" || { echo "collect-errors-test: FAIL (a plain method read its local through the abandoned proc's capture struct)"; ok=0; }; \
	seed=test/collect/seed; \
	SP_COLLECT_ERRORS=1 $(SPINEL) -c --rbs "$$seed" "$$seed/main.rb" -o "$$tmp/s.c" >"$$tmp/s.err" 2>&1; rc=$$?; \
	[ $$rc -ne 0 ] || { echo "collect-errors-test: FAIL (a contradicted --rbs seed was collected and then emitted anyway)"; ok=0; }; \
	n=$$(grep -c 'seed contradicted' "$$tmp/s.err"); \
	[ "$$n" -eq 2 ] || { echo "collect-errors-test: FAIL (collect mode reported $$n of 2 contradicted seeds)"; ok=0; }; \
	$(SPINEL) -c --rbs "$$seed" "$$seed/main.rb" -o "$$tmp/s2.c" >"$$tmp/s2.err" 2>&1; rc=$$?; \
	n=$$(grep -c 'seed contradicted' "$$tmp/s2.err"); \
	[ "$$n" -eq 2 ] || { echo "collect-errors-test: FAIL (without the flag the run reported $$n of 2 contradictions: every compile collects)"; ok=0; }; \
	[ $$rc -ne 0 ] || { echo "collect-errors-test: FAIL (a contradicted seed was emitted without the flag)"; ok=0; }; \
	$(SPINEL) "$$src" -c --no-line-map -o "$$tmp/g2.c" >"$$tmp/g2.err" 2>&1; rc=$$?; \
	[ $$rc -ne 0 ] || { echo "collect-errors-test: FAIL (a program with a gap compiled without the flag)"; ok=0; }; \
	[ ! -f "$$tmp/g2.c" ] || { echo "collect-errors-test: FAIL (a refused program's C was written)"; ok=0; }; \
	grep -q 'refusal, nothing written' "$$tmp/g2.err" || { echo "collect-errors-test: FAIL (the run did not close with the refusal count)"; ok=0; }; \
	rm -rf "$$tmp"; \
	tools/refusals.sh || ok=0; \
	if [ $$ok -eq 1 ]; then echo "collect-errors-test: pass"; else exit 1; fi

# The refusals the corpus prints (tools/refusals.sh --corpus): only the
# programs that refuse are listed. It compiles the whole corpus twice, so it
# is its own target rather than part of collect-errors-test.
refusals-corpus-test: $(SPINEL)
	@tools/refusals.sh --corpus

# The signal checks wait for the program (waitfor polls up to 10s, stopping
# when the program dies) instead of sleeping a second: under the gate's load
# a new binary can take longer than that to start.
alloc-report-test: $(SPINEL) $(SP_RT_LIB)
	@tmp=$$(mktemp -d /tmp/spinel-alloc.XXXXXX); ok=1; \
	$(SPINEL) test/alloc-report/sites.rb -o "$$tmp/sites" >/dev/null 2>&1 || { echo "alloc-report-test: FAIL (compile)"; exit 1; }; \
	SPINEL_ALLOC_REPORT="$$tmp/t.folded" "$$tmp/sites" > "$$tmp/t.out" 2>&1; \
	grep -q '^done$$' "$$tmp/t.out" || { echo "alloc-report-test: FAIL (program output)"; ok=0; }; \
	grep -qE '^alloc;[A-Za-z(][^;]* [0-9]+$$' "$$tmp/t.folded" || { echo "alloc-report-test: FAIL (no per-type alloc line)"; sed -n 1,5p "$$tmp/t.folded"; ok=0; }; \
	grep -qE '^# bytes ' "$$tmp/t.folded" || { echo "alloc-report-test: FAIL (no bytes line)"; ok=0; }; \
	SPINEL_ALLOC_REPORT="$$tmp/s.folded" SPINEL_ALLOC_SITES=1 "$$tmp/sites" > "$$tmp/s.out" 2>&1; \
	grep -q '^done$$' "$$tmp/s.out" || { echo "alloc-report-test: FAIL (program output with sites)"; ok=0; }; \
	if grep -qE '^alloc;.+;[A-Za-z(][^;]* [0-9]+$$' "$$tmp/s.folded"; then :; \
	else grep -qE '^alloc;[A-Za-z(][^;]* [0-9]+$$' "$$tmp/s.folded" || { echo "alloc-report-test: FAIL (sites run produced neither shape)"; sed -n 1,5p "$$tmp/s.folded"; ok=0; }; fi; \
	grep -qE '^alloc;[^;]*String [0-9]+$$' "$$tmp/t.folded" || { echo "alloc-report-test: FAIL (no String line without sites)"; ok=0; }; \
	grep -qE '^# bytes .*String [0-9]+$$' "$$tmp/t.folded" || { echo "alloc-report-test: FAIL (no String bytes line)"; ok=0; }; \
	if grep -qE '^alloc;.+;[A-Za-z(][^;]* [0-9]+$$' "$$tmp/s.folded"; then \
	  grep -qE '^alloc;.+;String [0-9]+$$' "$$tmp/s.folded" || { echo "alloc-report-test: FAIL (String has no site while other types do)"; grep String "$$tmp/s.folded" | head -2; ok=0; }; \
	fi; \
	if [ "$$(uname -s)" = Linux ]; then \
	  $(SPINEL) test/alloc-report/site_names.rb --profile -o "$$tmp/sn" >/dev/null 2>&1 || { echo "alloc-report-test: FAIL (compile site_names --profile)"; exit 1; }; \
	  SPINEL_ALLOC_REPORT="$$tmp/sn.folded" SPINEL_ALLOC_SITES=1 "$$tmp/sn" > "$$tmp/sn.out" 2>&1; \
	  grep -q '^700$$' "$$tmp/sn.out" || { echo "alloc-report-test: FAIL (site_names output)"; ok=0; }; \
	  grep -qE '^alloc;Tree#walk;String [0-9]+$$' "$$tmp/sn.folded" || { echo "alloc-report-test: FAIL (a --profile site was not named by its Ruby method)"; sed -n 1,8p "$$tmp/sn.folded"; ok=0; }; \
	  ! grep -qE '^(alloc;|# bytes )[^;]*\(\+0x' "$$tmp/sn.folded" || { echo "alloc-report-test: FAIL (an unstripped binary still reported a raw address)"; grep -E '\(\+0x' "$$tmp/sn.folded" | head -3; ok=0; }; \
	  mv "$$tmp/sn.symbols.json" "$$tmp/sn.map"; \
	  SPINEL_ALLOC_REPORT="$$tmp/snc.folded" SPINEL_ALLOC_SITES=1 "$$tmp/sn" >/dev/null 2>&1; \
	  grep -qE '^alloc;sp_Tree_walk[^;]*;String [0-9]+$$' "$$tmp/snc.folded" || { echo "alloc-report-test: FAIL (without the symbol map a site was not named by its C function)"; sed -n 1,8p "$$tmp/snc.folded"; ok=0; }; \
	  if command -v strip >/dev/null 2>&1; then \
	    if cp "$$tmp/sn" "$$tmp/sns" && strip "$$tmp/sns"; then \
	      SPINEL_ALLOC_REPORT="$$tmp/sns.folded" SPINEL_ALLOC_SITES=1 "$$tmp/sns" > "$$tmp/sns.out" 2>&1; \
	      grep -q '^700$$' "$$tmp/sns.out" && grep -qE '^alloc;.+;String [0-9]+$$' "$$tmp/sns.folded" || { echo "alloc-report-test: FAIL (a stripped binary lost its site rows)"; sed -n 1,5p "$$tmp/sns.folded"; ok=0; }; \
	    else echo "alloc-report-test: FAIL (could not make the stripped copy)"; ok=0; fi; \
	  fi; \
	fi; \
	$(SPINEL) test/alloc-report/straight_append.rb -o "$$tmp/sa" >/dev/null 2>&1 || { echo "alloc-report-test: FAIL (compile straight_append)"; exit 1; }; \
	SPINEL_ALLOC_REPORT="$$tmp/sa.folded" "$$tmp/sa" > "$$tmp/sa.out" 2>&1; \
	grep -q '^960$$' "$$tmp/sa.out" || { echo "alloc-report-test: FAIL (straight_append wrong length)"; ok=0; }; \
	awk '/^# bytes .*String /{n=$$NF} END{ if (n == "" || n+0 > 5000) exit 1 }' "$$tmp/sa.folded" || { echo "alloc-report-test: FAIL (straight-line appends allocate a multiple of the result: quadratic is back)"; grep String "$$tmp/sa.folded"; ok=0; }; \
	grep -q '^alloc;(unattributed) ' "$$tmp/s.folded" && { echo "alloc-report-test: FAIL (the stats table saturated on a normal run)"; ok=0; }; \
	$(CC) $(CFLAGS) -DSP_ALLOC_STATS=2 -Ilib -c lib/sp_alloc.c -o "$$tmp/sm.o" 2>/dev/null || { echo "alloc-report-test: FAIL (compile small-table sp_alloc)"; exit 1; }; \
	cp $(SP_RT_LIB) "$$tmp/sm.a" && ar d "$$tmp/sm.a" sp_alloc.o 2>/dev/null && ar r "$$tmp/sm.a" "$$tmp/sm.o" 2>/dev/null; \
	$(SPINEL) test/alloc-report/sites.rb -c --no-line-map -o "$$tmp/sm.c" >/dev/null 2>&1; \
	$(CC) $(CFLAGS) -Ilib "$$tmp/sm.c" "$$tmp/sm.a" $(LDFLAGS) $(PLATFORM_LIBS) -lm $(GC_FLAGS) -o "$$tmp/sm" 2>/dev/null || { echo "alloc-report-test: FAIL (link small-table binary)"; exit 1; }; \
	SPINEL_ALLOC_REPORT="$$tmp/sm.folded" SPINEL_ALLOC_SITES=1 "$$tmp/sm" >/dev/null 2>&1; \
	grep -q '^alloc;(unattributed) ' "$$tmp/sm.folded" || { echo "alloc-report-test: FAIL (a saturated table said nothing about it)"; sed -n 1,8p "$$tmp/sm.folded"; ok=0; }; \
	grep -q '^# note the stats table' "$$tmp/sm.folded" || { echo "alloc-report-test: FAIL (no note explaining the saturated run)"; ok=0; }; \
	sat=$$(awk '/;\(no-scan\) /{print $$NF}' "$$tmp/sm.folded" | head -1); \
	full=$$(awk '/;\(no-scan\) /{print $$NF}' "$$tmp/s.folded" | grep -x "$$sat" | head -1); \
	[ -n "$$sat" ] && [ "$$full" = "$$sat" ] || { echo "alloc-report-test: FAIL (a saturated run changed a surviving row: $$sat is no count of the full run's)"; awk '/;\(no-scan\) /{print $$NF}' "$$tmp/s.folded"; ok=0; }; \
	$(SPINEL) test/alloc-report/signal_dump.rb -o "$$tmp/sig" >/dev/null 2>&1 || { echo "alloc-report-test: FAIL (compile signal_dump)"; exit 1; }; \
	waitfor() { n=0; while [ $$n -lt 100 ]; do eval "$$2" && return 0; kill -0 $$1 2>/dev/null || return 1; sleep 0.1; n=$$((n+1)); done; return 1; }; \
	strings_in() { awk '/^alloc;.*String /{print $$NF; exit}' "$$1" 2>/dev/null; }; \
	SPINEL_ALLOC_REPORT="$$tmp/sig.folded" "$$tmp/sig" > "$$tmp/sig.out" 2>&1 & \
	sigpid=$$!; \
	if waitfor $$sigpid 'grep -q ready "$$tmp/sig.out" 2>/dev/null'; then \
	  kill -USR1 $$sigpid 2>/dev/null; waitfor $$sigpid '[ -n "$$(strings_in "$$tmp/sig.folded")" ]'; \
	  kill -0 $$sigpid 2>/dev/null || { echo "alloc-report-test: FAIL (the signal ended the program instead of dumping)"; ok=0; }; \
	  first=$$(strings_in "$$tmp/sig.folded"); \
	  [ -n "$$first" ] || { echo "alloc-report-test: FAIL (no report from a running program)"; ok=0; }; \
	  kill -USR1 $$sigpid 2>/dev/null; waitfor $$sigpid '[ "$$(strings_in "$$tmp/sig.folded")" -gt "$${first:-0}" ] 2>/dev/null'; \
	  second=$$(strings_in "$$tmp/sig.folded"); \
	  [ -n "$$second" ] && [ "$$second" -gt "$${first:-0}" ] || { echo "alloc-report-test: FAIL (the second signal did not re-dump a later table: $$first then $$second)"; ok=0; }; \
	else echo "alloc-report-test: FAIL (signal_dump did not start within 10s)"; ok=0; fi; \
	kill -9 $$sigpid 2>/dev/null; wait $$sigpid 2>/dev/null; \
	$(SPINEL) test/alloc-report/signal_dump_idle.rb -o "$$tmp/idle" >/dev/null 2>&1 || { echo "alloc-report-test: FAIL (compile signal_dump_idle)"; exit 1; }; \
	SPINEL_ALLOC_REPORT="$$tmp/idle.folded" "$$tmp/idle" > "$$tmp/idle.out" 2>&1 & \
	idlepid=$$!; \
	if waitfor $$idlepid '[ -s "$$tmp/idle.out" ]'; then \
	  kill -USR1 $$idlepid 2>/dev/null; waitfor $$idlepid 'grep -qE "^alloc;.*String [0-9]+$$" "$$tmp/idle.folded" 2>/dev/null'; \
	  kill -0 $$idlepid 2>/dev/null || { echo "alloc-report-test: FAIL (the signal ended the idle program)"; ok=0; }; \
	  grep -qE '^alloc;.*String [0-9]+$$' "$$tmp/idle.folded" 2>/dev/null || { echo "alloc-report-test: FAIL (an idle program did not report when signalled: the dump is waiting for an allocation that will never come)"; ok=0; }; \
	else echo "alloc-report-test: FAIL (signal_dump_idle did not start within 10s)"; ok=0; fi; \
	kill -9 $$idlepid 2>/dev/null; wait $$idlepid 2>/dev/null; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "alloc-report-test: pass"; else exit 1; fi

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

# The scope each local variable node, parameter and block-local is declared in
# (its `decl`, from Prism's scope nesting): test/decl/NAME.decl, written by
# tools/decl_check.sh --write. make test runs it.
.PHONY: decl-test
decl-test: $(SPINEL)
	@SPINEL=$(SPINEL) tools/decl_check.sh

# SIGINT with no trap: an Interrupt in the main thread (test/signal_default_interrupt.rb),
# and when nothing rescues it the ensure runs and the process ends by SIGINT, a parent reads 130 (#7202).
signal-default-test: $(SPINEL)
	@tmp=$$(mktemp -d "$${TMPDIR:-/tmp}/spinel-sigdef.XXXXXX"); ok=1; \
	$(SPINEL) test/signal/interrupt_unrescued.rb -o "$$tmp/iu" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  "$$tmp/iu" > "$$tmp/out" 2>/dev/null; rc=$$?; \
	  [ "$$rc" -eq 130 ] || { echo "signal-default-test: FAIL (exit $$rc, want 130: ended by SIGINT)"; ok=0; }; \
	  [ "$$(cat "$$tmp/out")" = "ensure ran" ] || { echo "signal-default-test: FAIL (the ensure did not run, or the program went on)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/interrupt_tight_loop.rb -o "$$tmp/tl" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile tight loop)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  [ "$$(timeout 10 "$$tmp/tl" 2>/dev/null)" = "loop interrupted" ] || { echo "signal-default-test: FAIL (a SIGINT did not reach a loop with no call: #9222's poll)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/interrupt_pure_iterator.rb -o "$$tmp/pi" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile pure iterator)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  [ "$$(timeout 10 "$$tmp/pi" 2>/dev/null | tr '\n' ' ')" = "each interrupted times interrupted " ] || { echo "signal-default-test: FAIL (a SIGINT did not reach a counting iterator with a pure block)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/interrupt_chunked_store.rb -o "$$tmp/cs" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile chunked store)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  [ "$$(timeout 10 "$$tmp/cs" 2>/dev/null | tr '\n' ' ')" = "ivar advanced struct advanced attr advanced cell advanced ivar pair in step " ] || { echo "signal-default-test: FAIL (a rescue of a SIGINT in a scalar loop read a store from before the loop: chunked loop)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/interrupt_rescue_locals.rb -o "$$tmp/rl" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile rescue locals)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  [ "$$(timeout 10 "$$tmp/rl" 2>/dev/null | tr '\n' ' ')" = "while in step def rescue in step ensure in step rescue => e passed it on nested while in step nested times in step else in step " ] || { echo "signal-default-test: FAIL (a rescue of a SIGINT in a scalar loop saw a pass half done: poll_rescue_frame)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/trap_pure_loop.rb -o "$$tmp/tp" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile trap pure loop)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  timeout 10 "$$tmp/tp" > "$$tmp/tp.out" 2>/dev/null; rc=$$?; \
	  [ "$$rc" -eq 0 ] && [ "$$(tr '\n' ' ' < "$$tmp/tp.out")" = "while stopped method stopped times stopped recursion stopped nest stopped " ] || { echo "signal-default-test: FAIL (a trap's proc did not run in a loop that computes only on scalars: it runs at a poll; exit $$rc)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/interrupt_recursion.rb -o "$$tmp/ir" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile recursion)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  [ "$$(timeout 10 "$$tmp/ir" 2>/dev/null)" = "recursion interrupted" ] || { echo "signal-default-test: FAIL (a SIGINT did not reach a recursion with no loop: the call graph lost its cycle, #9377)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/interrupt_initialize_recursion.rb -o "$$tmp/iir" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile initialize recursion)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  [ "$$(timeout -s KILL 10 "$$tmp/iir" 2>/dev/null)" = "recursion interrupted" ] || { echo "signal-default-test: FAIL (a SIGINT did not reach a recursion through new: the call graph lost the edge from new to initialize)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/interrupt_class_value_new.rb -o "$$tmp/icv" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile class value new)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  [ "$$(timeout -s KILL 10 "$$tmp/icv" 2>/dev/null)" = "recursion interrupted" ] || { echo "signal-default-test: FAIL (a SIGINT did not reach a recursion through new on a class value: the call graph lost the edge to every initialize)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/interrupt_super_new_recursion.rb -o "$$tmp/isn" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile super new recursion)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  [ "$$(timeout -s KILL 10 "$$tmp/isn" 2>/dev/null)" = "recursion interrupted" ] || { echo "signal-default-test: FAIL (a SIGINT did not reach a recursion through a program new's super)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/interrupt_mixed_new_recursion.rb -o "$$tmp/imn" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile mixed new recursion)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  [ "$$(timeout -s KILL 10 "$$tmp/imn" 2>/dev/null)" = "recursion interrupted" ] || { echo "signal-default-test: FAIL (a SIGINT did not reach a recursion through new on a class value that may take the builtin new: the call graph lost the edge to its initialize)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/interrupt_dynamic_call.rb -o "$$tmp/idc" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile dynamic call)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  [ "$$(timeout -s KILL 10 "$$tmp/idc" 2>/dev/null)" = "dynamic call interrupted" ] || { echo "signal-default-test: FAIL (a SIGINT did not reach a recursion through a proc's call made in a spliced yielder)"; ok=0; }; \
	fi; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "signal-default-test: pass"; else exit 1; fi

# #9222, on demand (a run whose outcome is down to where a signal lands is not
# a gate's): the reporter's allocating loop, 20 times, has to answer as CRuby
# every time; a SIGINT reaches a program blocked in gets on a pipe.
signal-safe-test: $(SPINEL)
	@tmp=$$(mktemp -d "$${TMPDIR:-/tmp}/spinel-sigsafe.XXXXXX"); ok=1; \
	$(SPINEL) test/signal/interrupt_allocating.rb -o "$$tmp/ia" >/dev/null 2>&1 || { echo "signal-safe-test: FAIL (compile)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do \
	  [ "$$(timeout 20 "$$tmp/ia" 2>&1 | tr '\n' ' ')" = "rescued 5001 ensure 4892 " ] || { echo "signal-safe-test: FAIL (run $$i)"; ok=0; break; }; \
	done; fi; \
	printf 'begin; gets; rescue Interrupt; puts "gets interrupted"; end\n' > "$$tmp/g.rb"; \
	$(SPINEL) "$$tmp/g.rb" -o "$$tmp/g" >/dev/null 2>&1 && mkfifo "$$tmp/ff" && \
	{ sleep 30 > "$$tmp/ff" & w=$$!; "$$tmp/g" < "$$tmp/ff" > "$$tmp/g.out" 2>&1 & p=$$!; sleep 0.3; kill -INT $$p; \
	  for k in 1 2 3 4 5 6 7 8 9 10; do kill -0 $$p 2>/dev/null || break; sleep 0.2; done; kill -9 $$p 2>/dev/null; kill $$w 2>/dev/null; \
	  [ "$$(cat "$$tmp/g.out")" = "gets interrupted" ] || { echo "signal-safe-test: FAIL (a SIGINT did not leave a gets blocked on a pipe)"; ok=0; }; }; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "signal-safe-test: pass"; else exit 1; fi

timing-test: $(SPINEL)
	@tools/timing_check.sh

# #7237: the tree-only desugar passes the fixpoint skips still change nothing
# when run (the shadow schedule, SP_SHADOW_GEN)
shadow-check: $(SPINEL)
	@tools/shadow_check.sh

plan-check-test: $(SPINEL)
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

# gate-rubyspec is listed first so it starts first: it is the leg that ran
# last. Its examples run through xargs, outside the job server, and at the
# default of nproc-2 workers it was still running long after the corpus legs
# had finished, on half the machine. Under the gate it takes every core.
# GATE_RUBYSPEC=0 leaves the rubyspec leg out, for a gate whose rubyspec run
# happens elsewhere at the same commit (the maintainer's merge cycle runs it
# on a second machine beside the CI lanes). A plain `make gate` runs it.
GATE_RUBYSPEC ?= 1
gate-legs: $(if $(filter 0,$(GATE_RUBYSPEC)),,gate-rubyspec) gate-test gate-bench gate-optcarrot gate-rubyboy gate-pkg-ondemand gate-props gate-method-table
# The corpus leg's C optimization level: -O1 under gcc, -O0 under clang, as
# the CI lanes have it (ci.yml's "Run tests"): gcc's -O1 prunes spinel_rt.h's
# unreferenced statics and compiles faster than its -O0, while clang's -O1
# optimizes every one of them.
GATE_TEST_OPT ?= $(if $(filter clang,$(CC_KIND)),-O0,-O1)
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
.PHONY: gate-pkg-ondemand
gate-pkg-ondemand: gate-pch
	+@$(MAKE) --no-print-directory pkg-ondemand-test OPT=$(GATE_TEST_OPT)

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
	+@$(MAKE) --no-print-directory alloc-report-test infer-test collect-errors-test spin-check diff-test scale-test traits-check-test ty-setter-check imemo-shadow-test bop-arity-check-test bop-callbacks-test bop-share-check-test poly-cold-test share-strings-test wrap-test process-clock-test
.PHONY: process-clock-test
process-clock-test: $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB)
	@CC="$(CC)" REF_RUBY="$(REF_RUBY)" ruby tools/process_clock_test.rb $(SPINEL)

# infer_type's answers kept across queries against fresh ones (#8852): a
# write the setters do not count shows as a differing answer. The whole
# corpus takes minutes (SPINEL_IMEMO=shadow on each program), so this runs a
# sample: the scale programs,
# optcarrot when `make optcarrot` has fetched it, and the programs the
# corpus showed differing with one setter's count taken out. A local's type
# uncounted differs in the first eight, a method's return type in the two
# after them, a node's type in route_object_ivar.rb.
IMEMO_SHADOW_PROGRAMS = test/proc_curry_arity_arg.rb test/issue_3071.rb \
  test/string_receiver_snapshot_copy.rb test/issue_3069.rb test/to_set_forms.rb \
  test/enumerator_produce_pair.rb test/issue_3174.rb test/set_comparator_block.rb \
  test/builtin_singleton_alias_user.rb test/kw_only_positional_hash_sym_local.rb \
  test/route_object_ivar.rb
imemo-shadow-test: $(SPINEL)
	@tmp=$$(mktemp -d /tmp/spinel-imemo.XXXXXX); ok=1; \
	gen () { sh test/scale/$$1.sh $$2 > "$$tmp/$$3" && test -s "$$tmp/$$3" || \
	  { echo "imemo-shadow-test: FAIL (test/scale/$$1.sh $$2 failed or wrote no program)"; rm -rf "$$tmp"; exit 1; }; }; \
	gen gen 100 g.rb; gen call_shapes 25 s.rb; \
	gen str_chain 100 k.rb; gen hash_store_boxed 64 h.rb; \
	set -- "$$tmp/g.rb" "$$tmp/s.rb" "$$tmp/k.rb" "$$tmp/h.rb" $(IMEMO_SHADOW_PROGRAMS); \
	[ -f build/optcarrot-single.rb ] && set -- "$$@" build/optcarrot-single.rb; \
	for f in "$$@"; do \
	  o=$$(SPINEL_IMEMO=shadow $(SPINEL) -c -o "$$tmp/o.c" "$$f" 2>&1); \
	  r=$$(echo "$$o" | sed -n 's/^imemo-shadow: [0-9]* kept answers, \([0-9]*\) differ$$/\1/p'); \
	  if [ "$$r" != 0 ]; then echo "imemo-shadow-test: FAIL ($$f: $${r:-no report})"; echo "$$o" | grep 'kept .*, fresh' | head -5; ok=0; fi; \
	done; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "imemo-shadow-test: pass"; else exit 1; fi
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
TY_GUARD_QUAL := -Werror=discarded-qualifiers $(if $(filter clang,$(CC_KIND)),-Werror=incompatible-pointer-types-discards-qualifiers)
# A typed container's store and search entry names come from its row (typed_elem_store_sfx): no src/ line
# formats one by hand or spells a deleted bytes entry, unless tools/entry_names.allow says why it cannot
# name one for a String kind.
entry-names-check:
	@ruby tools/entry_names_check.rb

ty-setter-check: $(SPINEL)
	@printf '%s\n' $(patsubst build/csrc/%.o,src/%.c,$(SPINEL_OBJ)) | \
	 xargs -P $(NPROC) -I{} $(CC) $(CFLAGS) -fsyntax-only -DSP_TY_GUARD $(TY_GUARD_QUAL) -Isrc -Ibuild/csrc {} && \
	 echo "ty-setter-check: pass"

# The ty_traits table (types.c) against the functions each column names,
# for every builtin kind, in both integer-overflow modes.
# Each builtin-op row with a count range of its own against CRuby's accepted
# counts for its class and name (the arity table, codegen_call.c), the
# Method#arity table against the same counts, and no stale keyword exemption.
bop-arity-check-test: $(SPINEL)
	@$(SPINEL) --check-bop-arity

# Committed identity observations; the gate needs no reference CRuby.
build/csrc/builtin_ops-share-check.o: src/builtin_ops.c src/builtin_share_spec.inc $(SPINEL_HDRS) | build/csrc
	$(CC) $(CFLAGS) -DSP_BOP_SHARE_CHECK -Isrc -Ibuild/csrc -c $< -o $@

build/csrc/main-share-check.o: src/main.c build/csrc/spinel_rev.h $(SPINEL_HDRS) | build/csrc
	$(CC) $(CFLAGS) -DSP_BOP_SHARE_CHECK -Isrc -Ibuild/csrc -c $< -o $@

SHARE_CHECK_OBJ = $(filter-out build/csrc/builtin_ops.o build/csrc/main.o,$(SPINEL_OBJ)) build/csrc/builtin_ops-share-check.o build/csrc/main-share-check.o
build/spinel-share-check: $(SHARE_CHECK_OBJ) build/csrc/sp_parse_lib.o build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(INLINE_RBS_LIBS) $(PLATFORM_OBJ)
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
# about 90 s, so it stays out of the gate. It needs a CRuby 4.0 with its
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
	@tmp=$$(mktemp -d /tmp/spinel-value-pos.XXXXXX); \
	printf '%s\n' 'require "builtins/enumerator"' > "$$tmp/builtin.rb"; \
	$(SPINEL) --dump-value-positions "$$tmp/builtin.rb" > "$$tmp/builtin.out" 2>&1; \
	$(SPINEL) --dump-value-positions test/value-pos/shapes.rb > "$$tmp/out" 2>&1; \
	if diff -u test/value-pos/shapes.expected "$$tmp/out" && $(SPINEL) --check-value-pos test/value-pos/shapes.rb && \
	   grep -Eq '^  EXPR #[0-9]+ LoadNode ' "$$tmp/builtin.out"; \
	then echo "value-pos-test: ok"; rm -rf "$$tmp"; \
	else echo "value-pos-test: FAIL"; rm -rf "$$tmp"; exit 1; fi

# The value edges (tools/value_edges.yml) against the pinned Prism gem's
# config.yml (vendor/prism/config.yml, which `make deps` fetches): every node
# kind and child field is annotated, the generated arms (src/value_pos_arms.inc)
# are current and each hand-written arm exists, so a PRISM_VERSION bump that adds
# a node kind or a field fails here until someone decides what it means. It is
# one of test-run's legs. A build on the Prism gem's own tree (PRISM_DIR from
# the gem) or with no Ruby skips it with a message, as rbs-seed-test skips
# without vendor/rbs. value-edges-regen rewrites the generated file after an
# edit of the annotation; neither needs more than a Ruby with its standard
# yaml library.
VALUE_EDGES_RUBY ?= ruby
value-edges-check:
	@if [ ! -f "$(PRISM_DIR)/config.yml" ]; then \
	  echo "value-edges-check: skipped ($(PRISM_DIR)/config.yml not found; run 'make deps')"; \
	elif ! command -v $(VALUE_EDGES_RUBY) >/dev/null 2>&1; then \
	  echo "value-edges-check: skipped (no $(VALUE_EDGES_RUBY))"; \
	else \
	  PRISM_CONFIG="$(PRISM_DIR)/config.yml" $(VALUE_EDGES_RUBY) tools/gen_value_edges.rb --check; \
	fi
value-edges-regen:
	@$(VALUE_EDGES_RUBY) tools/gen_value_edges.rb --write

# The implied calls (tools/implied_calls.yml): every node kind in
# src/node_kinds.inc is either given its calls or listed as having none, each
# field a row names is a field of its kind in Prism's config.yml (when
# vendor/prism has one), and the generated rows (src/implied_calls.inc) are
# current. A PRISM_VERSION bump that adds a node kind fails here until someone
# decides what it implies. One of test-run's legs. It needs only a Ruby with its
# standard yaml library, and is skipped without one.
implied-calls-check:
	@if ! command -v $(VALUE_EDGES_RUBY) >/dev/null 2>&1; then \
	  echo "implied-calls-check: skipped (no $(VALUE_EDGES_RUBY))"; \
	else \
	  PRISM_CONFIG="$(PRISM_DIR)/config.yml" $(VALUE_EDGES_RUBY) tools/gen_implied_calls.rb --check; \
	fi
implied-calls-regen:
	@PRISM_CONFIG="$(PRISM_DIR)/config.yml" $(VALUE_EDGES_RUBY) tools/gen_implied_calls.rb --write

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

# The node kinds (src/node_kinds.inc) against the same config.yml: Prism's node
# types, sorted, and the compiler's own (tools/gen_node_kinds.rb). A PRISM_VERSION
# bump that adds a node type fails here until `make node-kinds-regen` writes
# it in. One of test-run's legs, and skipped on the same terms as
# value-edges-check.
node-kinds-check:
	@if [ ! -f "$(PRISM_DIR)/config.yml" ]; then \
	  echo "node-kinds-check: skipped ($(PRISM_DIR)/config.yml not found; run 'make deps')"; \
	elif ! command -v $(VALUE_EDGES_RUBY) >/dev/null 2>&1; then \
	  echo "node-kinds-check: skipped (no $(VALUE_EDGES_RUBY))"; \
	else \
	  PRISM_CONFIG="$(PRISM_DIR)/config.yml" $(VALUE_EDGES_RUBY) tools/gen_node_kinds.rb --check; \
	fi
node-kinds-regen:
	@PRISM_CONFIG="$(PRISM_DIR)/config.yml" $(VALUE_EDGES_RUBY) tools/gen_node_kinds.rb --write

# The pre-installed packages' facts (src/package_facts.inc: which CRuby has
# loaded at boot, which ride a require as an add-on) against their manifests,
# the facts' one source (tools/gen_package_facts.rb). A manifest edit fails
# here until `make package-facts-regen` writes it in. One of test-run's legs.
package-facts-check:
	@if ! command -v $(VALUE_EDGES_RUBY) >/dev/null 2>&1; then \
	  echo "package-facts-check: skipped (no $(VALUE_EDGES_RUBY))"; \
	else \
	  $(VALUE_EDGES_RUBY) tools/gen_package_facts.rb --check; \
	fi
package-facts-regen:
	@$(VALUE_EDGES_RUBY) tools/gen_package_facts.rb --write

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

# The front end's scaling, measured as work rather than time: the counting
# compiler analyzes one generated program at K units and at 4K, and the ratio
# of the two work counts is compared with a limit. A linear front end gives 4;
# a pass that rescans the node table per node, the regression that came back
# four times before anyone profiled it (rubys/roundhouse#72), pushes it well
# past. The count is deterministic, so the test does not depend on the
# machine or its load. The pair is K=100 and K=400: at 25 -> 100 most of
# what is still superlinear is too small to show, and real applications are
# larger than either (rubys in #5035; lobsters is ~78K lines as emitted).
# The limit sits just above today's ratio (4.68, down from 5.61 before the
# #5035 fixes; 5.00 with the class facts; 5.21 since Strings are shared by
# reference, #6765: the share walk, once measured only in a -c leg of its
# own, now runs in every compile and adds about 0.2 at 4x, the next
# superlinear pass to profile). Lower it as the remaining passes are fixed.
SCALE_LIMIT ?= 5.4
# Not a timed test: the #5718 per-hop rescan gave ~450x here, and a work count cannot drift with the machine.
IE_FORWARD_LIMIT ?= 2.5
# The code generator's scaling: the same two programs compiled to C (-c), where
# the leg above stops after the analysis (--emit-rbs), so the count also holds
# every pass the emission runs. gen.sh's C grows linearly (4.03x at 4x the
# program) but the emission's work does not: the emission alone read 13.9x
# and the whole compile 6.39x. Sampled every 4,096 units, about 470M of the
# 1.16G units above 4x were walks of the program repeated per call site or per
# method: singleton_def_of under arity_violation, whose table was cached but
# rebuilt, a walk of the node table, whenever the emission had added a node
# since the last call (401 rebuilds for 1,200 calls at 400 units; it is now
# rebuilt from the declarations alone, which moved this leg's 6.51x to 6.33x),
# fi_fiber_stack_risk under emit_method_signature (now scanning only
# NK_ConstantReadNode and NK_CallNode and cached on Compiler as
# fiber_risk_memo, with method_inline_force fixing its set once per program),
# and scope_has_return's scan of NK_ReturnNode (now cached per scope on
# Compiler as scope_ret_has, keyed on nt_kind_gen(NK_ReturnNode) and the scope
# table). One walk of the node table per emitted method reads 7.66x. The count
# does not see a scan that compares ids before names: scope_is_shadowed's scan
# of every later scope, per class at every poly dispatch, was 11% of gen.sh
# 400's instructions, and answering it from a table (285b5a8ba) moved this leg
# from 6.40x to 6.39x. Dropping the share rule's wait rounds (#10325) cut the
# work at both sizes (100: -7.5%, 400: -5.3%) and so raised the ratio from
# 6.77x to 6.93x before those walks went. Today's ratio is 5.91x (605.2M ->
# 3,576.7M units); the limit sits ~5% above to lock in the improvement.
SCALE_CODEGEN_LIMIT ?= 6.2
# The argument binder's and the block-parameter typing's scaling: the call
# shapes they plan site by site (test/scale/call_shapes.sh), compiled to C at
# N=25 and N=100 units. A buffer method a whole name group defines behind a
# POLY seed, Strings lent to a parameter that appends, poly dispatch with
# arguments that run, splat and keyword plans, yield(*row) into block
# parameters, nullable locals, escaping blocks and writes past an array's
# end: gen.sh has none of them, so a pass that walks the program per call
# site of one costs it nothing. #6135's first an_local_has_alias, a walk of
# the node table per call site of a lent parameter, leaves gen.sh at 6.39x
# and reads 5.40x here (5.20x against 4.32x on its own base); a walk per
# argument the binder runs first reads 4.98x. Today's 4.28x is what is left
# once a diverging yield's typing stopped walking the table per yield (4.55x
# before); the limit sits about 5% above, and the same two walks, put back on
# top of that, read 5.19x and 4.73x. The count sees node accesses and name
# compares, not a pass's scan of its own side table: #6183's handle registry,
# scanned per lookup, took 4,798 steps at N=100 against a billion, which no
# count or clock sees at a test's size.
CALL_SHAPES_LIMIT ?= 4.5
# A String built by a chain of appends and another by a chain of bangs
# (test/scale/str_chain.sh), analyzed at 100 and 400 links. A pass that asks
# infer_type of every node re-inferred the chain below each one, and the
# ratio read 16.04x until an answer could outlive its query (#8852); 4.38x
# since. The limit sits about 5% above.
STR_CHAIN_LIMIT ?= 4.6
# Engine checks a desugar folds by id (test/scale/engine_folds.sh), at 4,000
# and 8,000 checks, each fold retyping nodes in place. The kind index counts
# the ids it copies and merges: moving a retyped node's id by shifting its
# kind's ids, once per node, read 2.50x here; one merge per kind at the next
# ask reads 2.00x.
ENGINE_FOLDS_LIMIT ?= 2.2
# N receiver uses of a constant that aliases a class, among N classes of other
# code (test/scale/alias_receivers.sh), compiled at 400 and 800 uses. Each use
# asks the load record for the class its node names (const_node_class_index).
# A pass that renamed each use to the class once asked after the previous
# use's rename, which rebuilt the record's point map over the whole program
# each time (799 rebuilds at 800 uses): 2.35x here, against 2.07x for the same
# program with the class named directly.
ALIAS_RECEIVERS_LIMIT ?= 2.2
# N `rescue Alias` sites, each with a `raise Alias`, among N classes of other
# code (test/scale/alias_raise_targets.sh), at 400 and 800 sites: the same
# question, asked by the raise and the rescue arm (const_node_match_class).
ALIAS_RAISE_LIMIT ?= 2.2
# Open method histories (test/scale/cond_defs.sh), compiled to C at K=200 and
# K=400: K define_methods under a run-time condition and K defs in one
# iterator's block of one class, and K classes with one of each. Each history
# gets its entry and each version's statement its cell's write; the writes of
# one statement list are placed in one rebuild of it, where one copy of the
# list per write grew as K^2.
COND_DEFS_LIMIT ?= 2.2
# The same program at K=800 and K=3200, by the whole compile's work: a
# parent map of the whole program rebuilt per history (nt_parents counts
# its walk) read 13.5x by CPU time, where the program reads 5.8x to 6.7x
# (the rest of the compiler grows faster than linearly in the K classes).
# It was timed until the count saw the walk; a time ratio moved with the
# machine's cores and load (#12183).
COND_DEFS_CPU_LIMIT ?= 6.5
# A Base with N subclasses and 200 methods calling two methods on one of
# them, at N=400 and N=800 (test/scale/face_landings.sh), by the work of
# the pre-fixpoint phase: the face each class a call may land on asks
# (ct_face_for) looked up Object's method_missing and the top-level methods
# once per class (3.27x; 1.97x without). Those lookups scan the scopes
# (sm_scan counts each scope it reads); the line was timed until the count
# saw them, and a time ratio moved with the machine's cores and load
# (#12183).
FACE_LANDINGS_LIMIT ?= 2.2
# N classes under a chain of six, each calling four class methods the
# chain's root defines in its body (test/scale/inherited_class_calls.sh), at
# N=200 and N=800, by the class structure phase's work: before the scope
# index is frozen each lookup of a call's name up the class's chain scanned
# every scope (specialize_inherited_cls_new, comp_name_answered): 13.85x at
# 4x the classes, 3.53x with one walk of the scopes per name for every
# class (comp_scope_batch_begin). sm_scan counts each scope it reads; the
# line was timed until it did, and a time ratio moved with the machine's
# cores and load (#12183).
INHERITED_CLASS_CALLS_LIMIT ?= 4.4
# N nested classes, each of a leaf name of its own (test/scale/class_qualification.sh),
# and ten calls per class, at N=400 and N=800: the work of the nested program
# less the work of the same program with the classes at the top level, which
# is what the classes cost, since the calls and the classes are the same.
# qualify_colliding_classes looked for a native_struct declaration among every
# call for each nested class; that extra work read 3.82x at 2x the classes
# (27.6 M units at 800 classes, 1.95 M now), and reads 2.39x with the
# declarations collected once. The limit sits between them. (The pairwise
# comparison of the classes' leaves is the same in both programs and cancels,
# so this leg does not measure it.)
CLASS_QUAL_LIMIT ?= 3.1
# N singleton defs on one class and sixteen arity-checked calls per def
# (test/scale/singleton_defs.sh), compiled to C at N=400 and N=800. The check
# of each call asks singleton_def_of whether the program defines the method on
# the constant's singleton, sixteen times per call (fifteen inference passes
# and the emission), and the list of the defs was scanned for each ask: 2.35x at 2x the defs (327 M of 1.2 G units
# at 800), and 2.04x with the defs hashed. The other change to singleton_def_of,
# rebuilding its table from the declarations and not from every node, is what
# the codegen leg above sees (6.51x to 6.33x); this leg does not.
SINGLETON_DEFS_LIMIT ?= 2.2
UNPLACED_DEFINERS_LIMIT ?= 2.3
# N Struct.new blocks of 128 calls each, beside sixteen top-level defs per
# block (test/scale/struct_blocks.sh), analyzed at N=100 and N=200. The pass
# that marks a block's class anonymous asks of every call in a block whether
# the program defines a method of that name: a scan of the defs per call and
# a node-table-sized buffer per block read 2.49x; the names hashed once and
# one buffer for the pass, 2.13x, as a compiler without the asks reads. The
# limit sits between them.
STRUCT_BLOCKS_LIMIT ?= 2.3
# Splices into one class (test/scale/splices.sh), compiled to C at K=200 and
# K=400: an included hook whose class_eval block runs K class_eval texts in
# its includer, and K texts in the class's own body, K over a constant list
# and K over a literal list. The graft asked, per constant-list site, whether
# a read of the constant changes it by scanning every constant and call of
# the program, and read 2.09x; asked of an index kept for the step
# (SceConsts), 2.03x. A whole-program rebuild per splice reads as K^2 here.
SPLICES_LIMIT ?= 2.2
# Class-body macros (test/scale/class_macros.sh), compiled to C at N=100
# and N=200 classes of ten calls each to a
# superclass's define_method macro: the walk runs each call at its point and
# splices the method it makes (ct_macro_form, host_splice). The pair reads
# 2.00x; a per-splice rebuild of a parent map, the kind lists or the load
# record reads as N^2.
CLASS_MACROS_LIMIT ?= 2.2
# One class of 2,000 such calls (test/scale/class_macros_one.sh) against the
# same 4,000 define_methods written out, both under graph at one size: the
# walk splices each call into the one body, and a row that visited the whole
# body per splice cost the macro program 1.46x the written one; visited once
# per body (lower_later), 1.03x. (K methods in one class cost more than
# linearly in the analysis whichever way they are written, so the pair is
# not K against 2K.)
CLASS_MACROS_ONE_LIMIT ?= 1.2
# One class of K macro calls that set per-class state and K that read it
# (test/scale/class_macro_state.sh), under graph at K = 200 and 400: each
# reading call follows the state from where the last call stood
# (ct_class_state), so the body is followed once; from the body's start
# at each call it reads as K^2.
CLASS_MACRO_STATE_LIMIT ?= 2.2
# N classes that each write and read a constant SIZE and nest a class In
# (test/scale/const_collisions.sh), at N = 400 and 800: the work of the
# constant steps alone (qualify_colliding_classes, elab_prov_apply,
# elab_header_owner, qualify_colliding_reads, elab_const_keys), which
# spinel-work prints per step. The whole compile's work hid them, being more
# than a hundred times theirs. The load record keys each write and read after
# the walk from its entity (elab_const_keys), so they grow with N. A builder
# B<i> = Class.new beside a header class B<i> is checked against the headers
# and writes of its name (qc_refuse_conditional_builder): a scan of every one
# for each builder is N^2. A class String::H<i> under a builtin parent is
# checked against the other writes of its name (qualify_colliding_classes): a
# scan of every write for each is N^2. The parent map's walk counts a unit per
# node (an_parent_map), so a pass that rebuilds the map once per node reads
# N^2 here too. The walk's lookup of a header's owner under a builtin's path
# (elab_header_entity, counted as elab_header_owner) reads the classes
# registered so far by name (LoadRecord) for each such header, not every class.
# The read of that class (String::H<i>.h) asks the load record for it by the
# Ruby path it spells (lr_class_by_core_path, lr_class_by_written_path_at),
# and the class pass renames the reads it asks about
# (qualify_colliding_reads): each of those was N^2, and each is an index or a
# rename after the questions.
CONST_COLLISIONS_LIMIT ?= 2.2
# Module functions (test/scale/module_functions.sh), compiled to C at N=100
# and N=200, in both load models: N modules of ten functions after a bare
# `module_function`, N of ten copied by name, a class per pair that extends
# both and defines a name on its singleton, and a loop that calls them. Each
# copy is a singleton version the load record holds and the call plan maps to
# the def's scope (ct_def_version); a pass that walks the record, the scopes
# or the copies per copy or per call reads as N^2. The pair reads 2.28x at
# N=100 and N=200 before copies are mapped (the rest of the compiler grows
# faster than linearly in the classes, as COND_DEFS_CPU_LIMIT says); the
# limit sits about 5% above. The same pair with each class reading both
# names before its own defs (`read`) keeps each extend's copy behind the own
# def, and the record asks every call of the name whether it meets the
# module's version (elab_version_met): it reads 2.29x to 2.33x, against
# 2.26x before those questions, so it takes the same limit. sm_scan counts
# each scope it reads (#12183), which showed register_extends' copies
# looking the class methods up by a scan of every scope, before the scope
# index is frozen: 2.51x and 2.63x. Those lookups read the scopes of the
# name now (smx, compiler.c), and the pairs read 2.20x and 2.24x.
MODULE_FUNCTIONS_LIMIT ?= 2.4
# N classes that each extend one module, read its method in the body and
# then define it on their own singleton (test/scale/shadowed_extends.sh), at
# N=400 and N=800: the work of that program less the work of the same
# classes extending nothing and reading no method (`plain`), which is what
# the extends, their copies and the shadowing questions cost. A question
# that read every call of the name (elab_version_met before its readers
# were filed by the classes their self may be, lr_readers) read 2.52x at 2x
# the classes; filed, 2.21x, as the copies alone read without the
# questions. The limit sits between them.
SHADOWED_EXTENDS_LIMIT ?= 2.35
# N classes, each given a module by `K.include(M)` at the top level, a
# singleton module by `singleton_class.prepend(S)` in its body and a module
# that extends itself (test/scale/explicit_mixins.sh), compiled to C at N=200
# and N=400: the work of that program less the work of the same classes with
# the modules' methods their own (`plain`), which is what the mixins and
# their copies cost. The load record's cells, rewritten after each copy, read
# 3.03x at 2x the classes, and 2.70x with the mixin passes held (elab_hold);
# a walk of every node per top-level mixin (erm_declared_as) was most of
# the rest: 2.42x with the names indexed once a pass, about what the plain
# program itself grows by (2.36x). The limit sits between them.
EXPLICIT_MIXINS_LIMIT ?= 2.55
# N classes that each include a shared module and one of their own
# (test/scale/include_copies.sh), compiled to C at N=200 and N=400: the work
# of that program less the work of the same classes with the modules'
# methods their own (`plain`), which is what the includes and their copies
# cost. The rebound marks (ie_rebound_marks), asked after each method an
# include copies, walked every call of the program again, as the table grew
# with each copy: 3.08x at 2x the classes; 2.49x walking the instance_eval
# and instance_exec calls alone (ie_rb_scan). The limit sits between them.
INCLUDE_COPIES_LIMIT ?= 2.8
# N methods that each test their own block parameter as an if's condition
# (test/scale/block_conditions.sh), compiled to C at N=200 and N=400: the
# work of that program less the work of the same methods testing an
# instance variable (`plain`), which is what the block_given? rewrite of
# the class structure phase costs. The rewrite walked the whole table for
# the method's writes and reads of the parameter, for each method: 4.00x at
# 2x the methods; 2.00x with each scope's locals indexed once.
BLOCK_CONDITIONS_LIMIT ?= 2.2
# N call sites desugar_missing_method_calls asks of String's chain, N/2
# mixins long, or splits (test/scale/missing_method_sites.sh), compiled to C
# at N=400 and N=800: the pass's counted work (node accesses and name
# compares; the relowering counts each listed send it visits). 3.76x at 2x
# the sites where each split of a String arm rebuilt the load record's map
# at the next site's undef ask, outside the plan frame; 2.37x with the
# asks in the frame (#12542). The limit sits between them.
MISSING_METHOD_SITES_LIMIT ?= 2.6
# K layers of two class methods calling both of the next layer bare, the
# last calling the first (test/scale/cmethod_cycles.sh), compiled to C at
# K=20 and K=40: the whole compile's counted work, 1.98x where each group
# of such calls is decided once (cm_self_cls_visit); a walk that worked a
# method out again on each path into it grew as 2^K. Each compile runs
# under a CPU-time limit, as the fan-out cases do, so such a walk fails the
# case instead of running on.
CMETHOD_CYCLES_LIMIT ?= 2.20
# A chain of forty bangs over a String a method answers, compiled to C with
# under a CPU-time limit, as the hash-literal fan-out is:
# strbuf_bang_self_local asked each link once per path that reaches it,
# exponential in the chain's length (25 links took more than ten minutes;
# 40 take a fraction of a second once each link is answered once per query).
# A chain of a hundred String appends, past the 64 links one emission
# flattens, is compiled the same way: repr_of of each outer link asked
# repr_of of the one below twice, so the compile doubled per link (more than
# a minute at 65; a fraction of a second now).
# A chain of sixty `concat` calls is compiled the same way, in both builds:
# emit_recv_snapshot rendered each link's receiver (the whole chain below it)
# to see whether its slot could be named, though that only matters when an
# argument rebinds the receiver, and the call was then emitted with the
# receiver again, so the compile doubled per link (ten seconds at 20 links,
# more than a minute at 25; a fraction of a second now).
# Each count is taken only from a compile that succeeded (sw): spinel-work
# prints its count from an atexit handler, also when the compile fails, so
# reading it alone would accept the ratio of a program that did not build.
scale-test: $(SPINEL_WORK)
	@sh test/scale/autoload_diamond.sh $(SPINEL_WORK)
	@tmp=$$(mktemp -d /tmp/spinel-scale.XXXXXX); \
	gen () { sh test/scale/$$1.sh $$2 > "$$tmp/$$3" && test -s "$$tmp/$$3" || \
	  { echo "scale-test: FAIL (test/scale/$$1.sh $$2 failed or wrote no program)"; rm -rf "$$tmp"; exit 1; }; }; \
	sw () { o=$$($(SPINEL_WORK) "$$@" 2>&1); r=$$?; \
	  if [ $$r -ne 0 ]; then echo "scale-test: FAIL (spinel-work exited $$r: $$*)" >&2; echo "$$o" | tail -3 >&2; return 1; fi; \
	  echo "$$o" | sed -n 's/^spinel-work: //p'; }; \
	sws () { st="$$1"; shift; o=$$($(SPINEL_WORK) "$$@" 2>&1); r=$$?; \
	  if [ $$r -ne 0 ]; then echo "scale-test: FAIL (spinel-work exited $$r: $$*)" >&2; echo "$$o" | tail -3 >&2; return 1; fi; \
	  t=$$(echo "$$o" | awk -v st=" $$st " '$$1 == "spinel-work-step:" && index(st, " " $$2 " ") { t += $$3; seen[$$2] = 1 } \
	    END { n = split(st, w, " "); for (i = 1; i <= n; i++) if (!(w[i] in seen)) { print w[i]; exit 1 } print t }') || \
	  { echo "scale-test: FAIL (spinel-work printed no step $$t: $$*)" >&2; return 1; }; echo "$$t"; }; \
	gen gen 100 a.rb; gen gen 400 b.rb; \
	wa=$$(sw --emit-rbs -o "$$tmp/a.rbs" "$$tmp/a.rb") || { rm -rf "$$tmp"; exit 1; }; \
	wb=$$(sw --emit-rbs -o "$$tmp/b.rbs" "$$tmp/b.rb") || { rm -rf "$$tmp"; exit 1; }; \
	ca=$$(sw -c -o "$$tmp/a.c" "$$tmp/a.rb") || { rm -rf "$$tmp"; exit 1; }; \
	cb=$$(sw -c -o "$$tmp/b.c" "$$tmp/b.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen call_shapes 25 s1.rb; gen call_shapes 100 s4.rb; \
	sa=$$(sw -c -o "$$tmp/s1.c" "$$tmp/s1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	sb=$$(sw -c -o "$$tmp/s4.c" "$$tmp/s4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen pivs_aliases 64 p64.rb; gen pivs_aliases 128 p128.rb; \
	pa=$$(sw -c -o "$$tmp/p64.c" "$$tmp/p64.rb") || { rm -rf "$$tmp"; exit 1; }; \
	pb=$$(sw -c -o "$$tmp/p128.c" "$$tmp/p128.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen hash_store_boxed 64 h64.rb; gen hash_store_boxed 128 h128.rb; \
	ha=$$(sw -c -o "$$tmp/h64.c" "$$tmp/h64.rb") || { rm -rf "$$tmp"; exit 1; }; \
	hb=$$(sw -c -o "$$tmp/h128.c" "$$tmp/h128.rb") || { rm -rf "$$tmp"; exit 1; }; \
	( ulimit -t 20; $(SPINEL_WORK) -c -o "$$tmp/hls.c" test/scale/hash_literal_sources_fanout.rb ) >/dev/null 2>&1 || \
	  { rm -rf "$$tmp"; echo "scale-test: FAIL (the hash-literal source walk revisited call sites along every path)"; exit 1; }; \
	( ulimit -t 20; $(SPINEL_WORK) -c -o "$$tmp/bch.c" test/share/bang_chain_held_receiver.rb ) >/dev/null 2>&1 || \
	  { rm -rf "$$tmp"; echo "scale-test: FAIL (a bang chain over a held receiver was asked once per path to each link, see strbuf_bang_self_local)"; exit 1; }; \
	( ulimit -t 20; $(SPINEL_WORK) -c -o "$$tmp/acl.c" test/string_append_chain_long.rb ) >/dev/null 2>&1 || \
	  { rm -rf "$$tmp"; echo "scale-test: FAIL (repr_of of a link of an append chain asked repr_of of the link below it twice, see repr_recv_boxed and strh_handle_call)"; exit 1; }; \
	( ulimit -t 20; $(SPINEL_WORK) -c -o "$$tmp/ccl.c" test/string_concat_chain_long.rb ) >/dev/null 2>&1 || \
	  { rm -rf "$$tmp"; echo "scale-test: FAIL (a concat chain's receiver was emitted twice per link, see emit_recv_snapshot)"; exit 1; }; \
	gen str_chain 100 k1.rb; gen str_chain 400 k4.rb; \
	ka=$$(sw --emit-rbs -o "$$tmp/k1.rbs" "$$tmp/k1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	kb=$$(sw --emit-rbs -o "$$tmp/k4.rbs" "$$tmp/k4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen engine_folds 4000 e4.rb; gen engine_folds 8000 e8.rb; \
	ea=$$(sw -c -o "$$tmp/e4.c" "$$tmp/e4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	eb=$$(sw -c -o "$$tmp/e8.c" "$$tmp/e8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen ie_forward_chain 2 f2.rb; gen ie_forward_chain 4 f4.rb; \
	fa=$$(sw -c -o "$$tmp/f2.c" "$$tmp/f2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	fb=$$(sw -c -o "$$tmp/f4.c" "$$tmp/f4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen alias_receivers 400 r4.rb; gen alias_receivers 800 r8.rb; \
	ra=$$(sw -c -o "$$tmp/r4.c" "$$tmp/r4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	rb=$$(sw -c -o "$$tmp/r8.c" "$$tmp/r8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen alias_raise_targets 400 t4.rb; gen alias_raise_targets 800 t8.rb; \
	ta=$$(sw -c -o "$$tmp/t4.c" "$$tmp/t4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	tb=$$(sw -c -o "$$tmp/t8.c" "$$tmp/t8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen splices 200 x2.rb; gen splices 400 x4.rb; \
	xa=$$(sw -c -o "$$tmp/x2.c" "$$tmp/x2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	xb=$$(sw -c -o "$$tmp/x4.c" "$$tmp/x4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen class_macros 100 m1.rb; gen class_macros 200 m2.rb; \
	ma=$$(sw -c -o "$$tmp/m1.c" "$$tmp/m1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	mb=$$(sw -c -o "$$tmp/m2.c" "$$tmp/m2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen class_macros_one "2000 written" o1.rb; gen class_macros_one 2000 o2.rb; \
	oa=$$(sw -c -o "$$tmp/o1.c" "$$tmp/o1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	ob=$$(sw -c -o "$$tmp/o2.c" "$$tmp/o2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen const_collisions 400 cc4.rb; gen const_collisions 800 cc8.rb; \
	ccs="qualify_colliding_classes elab_prov_apply elab_header_owner qualify_colliding_reads elab_const_keys"; \
	cca=$$(sws "$$ccs" -c -o "$$tmp/cc4.c" "$$tmp/cc4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	ccb=$$(sws "$$ccs" -c -o "$$tmp/cc8.c" "$$tmp/cc8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen class_macro_state 200 cs2.rb; gen class_macro_state 400 cs4.rb; \
	csa=$$(sw -c -o "$$tmp/cs2.c" "$$tmp/cs2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	csb=$$(sw -c -o "$$tmp/cs4.c" "$$tmp/cs4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen cond_defs 200 q2.rb; gen cond_defs 400 q4.rb; \
	qa=$$(sw -c -o "$$tmp/q2.c" "$$tmp/q2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	qb=$$(sw -c -o "$$tmp/q4.c" "$$tmp/q4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen class_qualification "400 nested" yn4.rb; gen class_qualification "800 nested" yn8.rb; \
	gen class_qualification "400 top" yt4.rb; gen class_qualification "800 top" yt8.rb; \
	yna=$$(sw --emit-rbs -o "$$tmp/yn4.rbs" "$$tmp/yn4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	ynb=$$(sw --emit-rbs -o "$$tmp/yn8.rbs" "$$tmp/yn8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	yta=$$(sw --emit-rbs -o "$$tmp/yt4.rbs" "$$tmp/yt4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	ytb=$$(sw --emit-rbs -o "$$tmp/yt8.rbs" "$$tmp/yt8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen singleton_defs 400 ud4.rb; gen singleton_defs 800 ud8.rb; \
	uda=$$(sw -c -o "$$tmp/ud4.c" "$$tmp/ud4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	udb=$$(sw -c -o "$$tmp/ud8.c" "$$tmp/ud8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen struct_blocks 100 sb1.rb; gen struct_blocks 200 sb2.rb; \
	sba=$$(sw --emit-rbs -o "$$tmp/sb1.rbs" "$$tmp/sb1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	sbb=$$(sw --emit-rbs -o "$$tmp/sb2.rbs" "$$tmp/sb2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen module_functions 100 jf1.rb; gen module_functions 200 jf2.rb; \
	jia=$$(sw -c -o "$$tmp/jf1.c" "$$tmp/jf1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	jib=$$(sw -c -o "$$tmp/jf2.c" "$$tmp/jf2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen unplaced_definers 200 ue2.rb; gen unplaced_definers 400 ue4.rb; \
	uea=$$(sw -c -o "$$tmp/ue2.c" "$$tmp/ue2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	ueb=$$(sw -c -o "$$tmp/ue4.c" "$$tmp/ue4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen shadowed_extends 400 se4.rb; gen shadowed_extends 800 se8.rb; \
	gen shadowed_extends "400 plain" sp4.rb; gen shadowed_extends "800 plain" sp8.rb; \
	sea=$$(sw -c -o "$$tmp/se4.c" "$$tmp/se4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	seb=$$(sw -c -o "$$tmp/se8.c" "$$tmp/se8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	spa=$$(sw -c -o "$$tmp/sp4.c" "$$tmp/sp4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	spb=$$(sw -c -o "$$tmp/sp8.c" "$$tmp/sp8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen explicit_mixins 200 em2.rb; gen explicit_mixins 400 em4.rb; \
	gen explicit_mixins "200 plain" ep2.rb; gen explicit_mixins "400 plain" ep4.rb; \
	ema=$$(sw -c -o "$$tmp/em2.c" "$$tmp/em2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	emb=$$(sw -c -o "$$tmp/em4.c" "$$tmp/em4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	epa=$$(sw -c -o "$$tmp/ep2.c" "$$tmp/ep2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	epb=$$(sw -c -o "$$tmp/ep4.c" "$$tmp/ep4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen module_functions "100 read" jr1.rb; gen module_functions "200 read" jr2.rb; \
	jra=$$(sw -c -o "$$tmp/jr1.c" "$$tmp/jr1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	jrb=$$(sw -c -o "$$tmp/jr2.c" "$$tmp/jr2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen include_copies 200 ic2.rb; gen include_copies 400 ic4.rb; \
	gen include_copies "200 plain" ip2.rb; gen include_copies "400 plain" ip4.rb; \
	ica=$$(sw -c -o "$$tmp/ic2.c" "$$tmp/ic2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	icb=$$(sw -c -o "$$tmp/ic4.c" "$$tmp/ic4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	ipa=$$(sw -c -o "$$tmp/ip2.c" "$$tmp/ip2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	ipb=$$(sw -c -o "$$tmp/ip4.c" "$$tmp/ip4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen block_conditions 200 bc2.rb; gen block_conditions 400 bc4.rb; \
	gen block_conditions "200 plain" bp2.rb; gen block_conditions "400 plain" bp4.rb; \
	bca=$$(sw -c -o "$$tmp/bc2.c" "$$tmp/bc2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	bcb=$$(sw -c -o "$$tmp/bc4.c" "$$tmp/bc4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	bpa=$$(sw -c -o "$$tmp/bp2.c" "$$tmp/bp2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	bpb=$$(sw -c -o "$$tmp/bp4.c" "$$tmp/bp4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen cond_defs 800 q8.rb; gen cond_defs 3200 q32.rb; \
	qta=$$(sw -c -o "$$tmp/q8.c" "$$tmp/q8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	qtb=$$(sw -c -o "$$tmp/q32.c" "$$tmp/q32.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen face_landings 400 fl4.rb; gen face_landings 800 fl8.rb; \
	fla=$$(sws an_pre_fixpoint -c -o "$$tmp/fl4.c" "$$tmp/fl4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	flb=$$(sws an_pre_fixpoint -c -o "$$tmp/fl8.c" "$$tmp/fl8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen inherited_class_calls 200 ih2.rb; gen inherited_class_calls 800 ih8.rb; \
	iha=$$(sws an_class_structure -c -o "$$tmp/ih2.c" "$$tmp/ih2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	ihb=$$(sws an_class_structure -c -o "$$tmp/ih8.c" "$$tmp/ih8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen missing_method_sites 400 mm4.rb; gen missing_method_sites 800 mm8.rb; \
	mma=$$(sws desugar_missing_method_calls -c -o "$$tmp/mm4.c" "$$tmp/mm4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	mmb=$$(sws desugar_missing_method_calls -c -o "$$tmp/mm8.c" "$$tmp/mm8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen cmethod_cycles 20 cy2.rb; gen cmethod_cycles 40 cy4.rb; \
	cya=$$(ulimit -t 20; sw -c -o "$$tmp/cy2.c" "$$tmp/cy2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	cyb=$$(ulimit -t 20; sw -c -o "$$tmp/cy4.c" "$$tmp/cy4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	rm -rf "$$tmp"; \
	if [ -z "$$wa" ] || [ -z "$$wb" ] || [ -z "$$fa" ] || [ -z "$$fb" ] || [ -z "$$pa" ] || [ -z "$$pb" ] || \
	   [ -z "$$ha" ] || [ -z "$$hb" ] || [ -z "$$ca" ] || [ -z "$$cb" ] || [ -z "$$sa" ] || [ -z "$$sb" ] || \
	   [ -z "$$ka" ] || [ -z "$$kb" ] || [ -z "$$ea" ] || [ -z "$$eb" ] || [ -z "$$ra" ] || [ -z "$$rb" ] || [ -z "$$ta" ] || [ -z "$$tb" ] || \
	   [ -z "$$xa" ] || [ -z "$$xb" ] || [ -z "$$ma" ] || [ -z "$$mb" ] || [ -z "$$oa" ] || [ -z "$$ob" ] || [ -z "$$qa" ] || [ -z "$$qb" ] || \
	   [ -z "$$yna" ] || [ -z "$$ynb" ] || [ -z "$$yta" ] || [ -z "$$ytb" ] || \
	   [ -z "$$uda" ] || [ -z "$$udb" ] || [ -z "$$sba" ] || [ -z "$$sbb" ] || \
	   [ -z "$$jia" ] || [ -z "$$jib" ] || [ -z "$$uea" ] || [ -z "$$ueb" ] || \
	   [ -z "$$jra" ] || [ -z "$$jrb" ] || \
	   [ -z "$$sea" ] || [ -z "$$seb" ] || [ -z "$$spa" ] || [ -z "$$spb" ] || \
	   [ -z "$$ica" ] || [ -z "$$icb" ] || [ -z "$$ipa" ] || [ -z "$$ipb" ] || \
	   [ -z "$$bca" ] || [ -z "$$bcb" ] || [ -z "$$bpa" ] || [ -z "$$bpb" ] || [ -z "$$cya" ] || [ -z "$$cyb" ]; then \
	  echo "scale-test: FAIL (the counting compiler reported no work count)"; exit 1; fi; \
	awk -v a="$$ha" -v b="$$hb" 'BEGIN { r = b / a; \
	  printf "scale-test: boxed Hash store work at 2x the methods is %.2fx (limit 2.20)\n", r; exit (r > 2.20) }' || \
	  { echo "scale-test: FAIL (a boxed Hash store rescanned unrelated method bodies)"; exit 1; }; \
	awk -v a="$$pa" -v b="$$pb" 'BEGIN { r = b / a; \
	  printf "scale-test: boxed-receiver alias work at 2x the writes is %.2fx (limit 2.20)\n", r; exit (r > 2.20) }' || \
	  { echo "scale-test: FAIL (the boxed-receiver walk revisited local writes along every alias path)"; exit 1; }; \
	awk -v a="$$fa" -v b="$$fb" -v lim="$(IE_FORWARD_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: instance_eval forwarding work at 2x the wrappers is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the instance_eval forwarding walk grew superlinearly in the wrapper classes, see build_ie_map)"; exit 1; }; \
	awk -v a="$$ra" -v b="$$rb" -v lim="$(ALIAS_RECEIVERS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: alias receiver work at 2x the uses is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (an alias receiver's ask rebuilt the load record, see const_node_class_index)"; exit 1; }; \
	awk -v a="$$ta" -v b="$$tb" -v lim="$(ALIAS_RAISE_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: alias raise and rescue work at 2x the sites is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a raised or rescued alias's ask rebuilt the load record, see const_node_match_class)"; exit 1; }; \
	awk -v a="$$wa" -v b="$$wb" -v lim="$(SCALE_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: work at 4x the program is %.2fx (linear 4.00, limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the front end grew superlinearly: some pass rescans per node; profile per pass, see rubys/roundhouse#72)"; exit 1; }; \
	awk -v a="$$ca" -v b="$$cb" -v lim="$(SCALE_CODEGEN_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: work at 4x the program, compiled to C, is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the C emission grew superlinearly: some pass rescans per method or call site; compare the -c and --emit-rbs counts)"; exit 1; }; \
	awk -v a="$$sa" -v b="$$sb" -v lim="$(CALL_SHAPES_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: call-shape work at 4x the units, compiled to C, is %.2fx (linear 4.00, limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a binding or block-typing pass grew superlinearly: it rescans per call site or argument, see test/scale/call_shapes.sh)"; exit 1; }; \
	awk -v a="$$ka" -v b="$$kb" -v lim="$(STR_CHAIN_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: the analysis of a String chain at 4x the links is %.2fx (linear 4.00, limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the analysis grew superlinearly in the length of a chain: infer_type re-inferred the chain per node, see infer_memo_boundary and SPINEL_IMEMO=shadow, #8852)"; exit 1; }; \
	awk -v a="$$ea" -v b="$$eb" -v lim="$(ENGINE_FOLDS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: engine-check folds at 2x the checks are %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (retyping nodes grew superlinearly: the kind index moved ids per retyped node, see nki_apply_moves)"; exit 1; }; \
	awk -v a="$$xa" -v b="$$xb" -v lim="$(SPLICES_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: splice work at 2x the splices is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a splice or a class_eval graft rescanned the program: see host_splice, lower_span and SceConsts)"; exit 1; }; \
	awk -v a="$$ma" -v b="$$mb" -v lim="$(CLASS_MACROS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: class-body macro work at 2x the calls is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a class-body macro's splice rebuilt a whole-program fact: see ct_macro_form and host_splice)"; exit 1; }; \
	awk -v a="$$oa" -v b="$$ob" -v lim="$(CLASS_MACROS_ONE_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: one class of macro calls against its methods written out is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a row visited the whole class body per macro call: see lower_later and lower_span)"; exit 1; }; \
	awk -v a="$$cca" -v b="$$ccb" -v lim="$(CONST_COLLISIONS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: colliding constant work at 2x the classes is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the colliding constants' steps grew superlinearly: see qualify_colliding_classes, elab_prov_apply, elab_header_owner, qualify_colliding_reads and elab_const_keys)"; exit 1; }; \
	awk -v a="$$csa" -v b="$$csb" -v lim="$(CLASS_MACRO_STATE_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: class-body macro state work at 2x the calls is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a macro call followed the class's state from the body's start: see ct_class_state)"; exit 1; }; \
	awk -v a="$$qa" -v b="$$qb" -v lim="$(COND_DEFS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: open method history work at 2x the histories is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the open histories' entries or their cell writes grew superlinearly: see ver_named_one and ver_cells_write)"; exit 1; }; \
	awk -v na="$$yna" -v nb="$$ynb" -v ta="$$yta" -v tb="$$ytb" -v lim="$(CLASS_QUAL_LIMIT)" 'BEGIN { a = na - ta; b = nb - tb; \
	  r = b / (a < 1 ? 1 : a); \
	  printf "scale-test: nested class qualification work at 2x the classes is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the work of the nested classes grew superlinearly: qualify_colliding_classes asked every call about each class's native_struct declaration, see qc_native_leaf_declared)"; exit 1; }; \
	awk -v a="$$uda" -v b="$$udb" -v lim="$(SINGLETON_DEFS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: singleton def check work at 2x the defs, compiled to C, is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the arity check of a call scanned the singleton defs: see singleton_def_of)"; exit 1; }; \
	awk -v a="$$uea" -v b="$$ueb" -v lim="$(UNPLACED_DEFINERS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: unplaced definer work at 2x the bodies is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the extents of the bodies without a load point, or a run predicate over them, grew superlinearly: see lr_extents and lr_in_body)"; exit 1; }; \
	awk -v a="$$sba" -v b="$$sbb" -v lim="$(STRUCT_BLOCKS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: Struct block anonymity work at 2x the blocks is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the anonymity pass scanned the program per call of a Struct block: see block_only_declares)"; exit 1; }; \
	awk -v a="$$jia" -v b="$$jib" -v lim="$(MODULE_FUNCTIONS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: module function work at 2x the modules is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a module function's copy or its mapping to the def grew superlinearly: see ct_def_version and mf_copy_entries)"; exit 1; }; \
	awk -v a="$$jra" -v b="$$jrb" -v lim="$(MODULE_FUNCTIONS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: kept extend copy work at 2x the modules is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the calls that meet an extend's version were asked superlinearly: see elab_version_met)"; exit 1; }; \
	awk -v na="$$sea" -v nb="$$seb" -v ta="$$spa" -v tb="$$spb" -v lim="$(SHADOWED_EXTENDS_LIMIT)" 'BEGIN { a = na - ta; b = nb - tb; \
	  if (a <= 0 || b <= 0) { printf "scale-test: FAIL (the shadowing classes cost no more than the plain ones, %d - %d and %d - %d: the difference measures nothing; see test/scale/shadowed_extends.sh)\n", na, ta, nb, tb; exit 2 } \
	  r = b / a; \
	  printf "scale-test: shadowed extend work at 2x the classes is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { [ $$? -eq 2 ] || echo "scale-test: FAIL (each shadowing question read every call of the name: see lr_readers)"; exit 1; }; \
	awk -v na="$$ema" -v nb="$$emb" -v ta="$$epa" -v tb="$$epb" -v lim="$(EXPLICIT_MIXINS_LIMIT)" 'BEGIN { a = na - ta; b = nb - tb; \
	  if (a <= 0 || b <= 0) { printf "scale-test: FAIL (the mixed-in classes cost no more than the plain ones, %d - %d and %d - %d: the difference measures nothing; see test/scale/explicit_mixins.sh)\n", na, ta, nb, tb; exit 2 } \
	  r = b / a; \
	  printf "scale-test: explicit mixin work at 2x the classes is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { [ $$? -eq 2 ] || echo "scale-test: FAIL (the mixins grew superlinearly: a walk of the program per mixin statement, see erm_declared_as, or the load record's cells rewritten per copy, see elab_hold)"; exit 1; }; \
	awk -v na="$$ica" -v nb="$$icb" -v ta="$$ipa" -v tb="$$ipb" -v lim="$(INCLUDE_COPIES_LIMIT)" 'BEGIN { a = na - ta; b = nb - tb; \
	  if (a <= 0 || b <= 0) { printf "scale-test: FAIL (the including classes cost no more than the plain ones, %d - %d and %d - %d: the difference measures nothing; see test/scale/include_copies.sh)\n", na, ta, nb, tb; exit 2 } \
	  r = b / a; \
	  printf "scale-test: include copy work at 2x the classes is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { [ $$? -eq 2 ] || echo "scale-test: FAIL (the rebound marks walked every call of the program once per method an include copies: see ie_rb_scan)"; exit 1; }; \
	awk -v na="$$bca" -v nb="$$bcb" -v ta="$$bpa" -v tb="$$bpb" -v lim="$(BLOCK_CONDITIONS_LIMIT)" 'BEGIN { a = na - ta; b = nb - tb; \
	  if (a <= 0 || b <= 0) { printf "scale-test: FAIL (the block conditions cost no more than the plain ones, %d - %d and %d - %d: the difference measures nothing; see test/scale/block_conditions.sh)\n", na, ta, nb, tb; exit 2 } \
	  r = b / a; \
	  printf "scale-test: block condition work at 2x the methods is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { [ $$? -eq 2 ] || echo "scale-test: FAIL (the block_given? rewrite walked the whole table for each method's block parameter: see an_phase_class_structure)"; exit 1; }; \
	awk -v a="$$qta" -v b="$$qtb" -v lim="$(COND_DEFS_CPU_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: open method history work at 4x the histories is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the open histories' asks or makes did work the count does not see once per history, such as a whole-program map: see ver_entries_build)"; exit 1; }; \
	awk -v a="$$fla" -v b="$$flb" -v lim="$(FACE_LANDINGS_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: visibility face work at 2x the landing classes is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (each class a call may land on asked lookups that answer the same for every class: see ct_face_for)"; exit 1; }; \
	awk -v a="$$iha" -v b="$$ihb" -v lim="$(INHERITED_CLASS_CALLS_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: inherited class method lookup work at 4x the classes is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (each class-body call scanned every scope per ancestor for its name: see comp_scope_batch_begin)"; exit 1; }; \
	awk -v a="$$mma" -v b="$$mmb" -v lim="$(MISSING_METHOD_SITES_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: missing-method split work at 2x the call sites is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (desugar_missing_method_calls's counted work grew faster than its call sites, as where an undef ask rebuilt the map per site outside the plan frame: see cplan_undef_at and cplan_undef_before)"; exit 1; }; \
	awk -v a="$$cya" -v b="$$cyb" -v lim="$(CMETHOD_CYCLES_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: receiving-class work at 2x a cycle of bare class-method calls is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a class method in a cycle of bare calls was worked out again on each path into it: see cm_self_cls_visit)"; exit 1; }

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
# on them (a cost is explained in the pull request).
gate-props: run-scale-test gate-costs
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
LINE_MAP_SAMPLE = $(shell ls test/*.rb | awk 'NR % 10 == 0') test/setjmp_local_volatile.rb test/hcv_text_size_line_map.rb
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
gate-props: unit-stability-test

# --exceptions=abort on the host (docs/baremetal-exceptions.md): a raise
# prints `Class: message` after the program's own output and traps, with no
# at_exit hook; a -g build gives the full report and runs the hook; rescue
# is refused naming the flag.
exceptions-abort-test: $(SPINEL) $(SP_RT_NOEXC_LIB) $(SP_RT_NOEXC_REPORT_LIB)
	@tmp=$$(mktemp -d /tmp/spinel-exc-abort.XXXXXX); ok=1; t=test/exceptions_abort/raise_reports.rb; \
	if ! $(SPINEL) --exceptions=abort $$t -o $$tmp/a >/dev/null 2>$$tmp/build; then echo "exceptions-abort-test: FAIL (build)"; head -3 $$tmp/build; ok=0; \
	else $$tmp/a >$$tmp/out 2>$$tmp/err </dev/null; rc=$$?; \
	  { [ $$rc -ne 0 ] && grep -qx 'before' $$tmp/out && ! grep -q 'at_exit ran' $$tmp/out && grep -qx 'ArgumentError: bad value 7' $$tmp/err; } || \
	    { echo "exceptions-abort-test: FAIL (the raise did not print Class: message and trap, rc=$$rc)"; cat $$tmp/out $$tmp/err | head -4; ok=0; }; fi; \
	if ! $(SPINEL) --exceptions=abort -g $$t -o $$tmp/g >/dev/null 2>$$tmp/build; then echo "exceptions-abort-test: FAIL (build -g)"; head -3 $$tmp/build; ok=0; \
	else $$tmp/g >$$tmp/out 2>$$tmp/err </dev/null; rc=$$?; \
	  { [ $$rc -ne 0 ] && grep -q 'at_exit ran' $$tmp/out && grep -q 'bad value 7 (ArgumentError)' $$tmp/err; } || \
	    { echo "exceptions-abort-test: FAIL (-g: no full report or no at_exit, rc=$$rc)"; cat $$tmp/out $$tmp/err | head -4; ok=0; }; fi; \
	printf 'begin\n  raise "x"\nrescue\nend\n' > $$tmp/r.rb; \
	if $(SPINEL) --exceptions=abort $$tmp/r.rb -o $$tmp/r >/dev/null 2>$$tmp/build || ! grep -q 'exceptions=abort' $$tmp/build; then \
	  echo "exceptions-abort-test: FAIL (rescue was not refused naming the flag)"; ok=0; fi; \
	rm -rf "$$tmp"; [ $$ok = 1 ] && echo "exceptions-abort-test: pass" || exit 1
gate-props: exceptions-abort-test

# An --incremental build links the binary a from-scratch build gives, and a
# local edit recompiles a bounded number of units (tools/incremental_test.sh):
# warm builds of the scale program's edits against SPINEL_NO_CACHE=1 builds,
# the refused flags, a unit directory's shape, a planted missing declaration,
# a corpus smoke, two builds on one cache and the prune. The archives are
# prerequisites because every check links, threaded programs included.
incremental-test: $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB)
	@tools/incremental_test.sh $(SPINEL)
gate-props: incremental-test

# Wall times, units and misses of the plain, --jobs and --incremental builds
# of the scale program, cold, warm after each edit and as a no-op, at two unit
# sizes, as a Markdown table (tools/incremental_bench.sh). The scale program
# has K=100 and K=400 units unless INCREMENTAL_BENCH_K lists others. Minutes
# long, so not a gate leg.
incremental-bench: $(SPINEL) $(SP_RT_LIB)
	@tools/incremental_bench.sh $(foreach k,$(INCREMENTAL_BENCH_K),-k $(k)) $(SPINEL)

line-map-check: $(SPINEL) $(LINE_MAP_RBS)
	@ok=1; \
	tools/line_map_check.sh -j $(NPROC) $(LINE_MAP_SAMPLE) || ok=0; \
	tools/line_map_check.sh -j $(NPROC) $(LINE_MAP_SAMPLE) $(wildcard test/share/*.rb) || ok=0; \
	if [ -n "$(LINE_MAP_RBS)" ]; then \
	  tools/line_map_check.sh -j $(NPROC) --rbs test/rbs-seed/sig test/rbs-seed/shared_rbs_split_tail.rb || ok=0; \
	else echo "line-map-check: --rbs skipped (vendor/rbs not fetched; run 'make deps')"; fi; \
	d=$$(mktemp -d "$${TMPDIR:-/tmp}/spinel-line-map.XXXXXX") || exit 2; \
	w="$$d/setjmp goto for (while (do {SP_GC_ROOT sp_gc_nroots"; mkdir -p "$$w"; \
	cp test/gc_root_elided_array_slot.rb test/setjmp_local_volatile.rb test/each_return_value.rb "$$w/"; \
	tools/line_map_check.sh "$$w"/*.rb || ok=0; \
	rm -rf "$${d:?}"; \
	[ $$ok -eq 1 ]

gate-props: bisect-test
bisect-test: $(SPINEL) bin/spinel-bisect
	@ok=1; B=test/fixtures/bisect; f=test/gc_root_elided_array_slot.rb; \
	TMPDIR=$$(mktemp -d /tmp/spinel-bisect-test.XXXXXX); export TMPDIR; \
	fail() { echo "bisect-test: FAIL ($$1: rc=$$rc)"; echo "$$out"; ok=0; }; \
	out=$$(CULPRITS='root-elide@Lut#load:@lut' $(SPINEL) bisect $$f --oracle-cmd $$B/oracle.sh 2>&1); rc=$$?; \
	[ $$rc -eq 0 ] && echo "$$out" | grep -q '^spinel bisect: localized$$' && \
	  [ "$$(echo "$$out" | grep '^key ')" = 'key root-elide@Lut#load:@lut' ] || fail "one decision"; \
	out=$$(CULPRITS='root-frame@Sprites#place gc-save@Lut#load' $(SPINEL) bisect $$f --oracle-cmd $$B/oracle.sh 2>&1); rc=$$?; \
	[ $$rc -eq 0 ] && [ "$$(echo "$$out" | grep '^key ' | sort | tr '\n' ' ')" = 'key gc-save@Lut#load key root-frame@Sprites#place ' ] || \
	  fail "two decisions that are only wrong together"; \
	out=$$($(SPINEL) bisect $$f --oracle-cmd $$B/oracle.sh 2>&1); rc=$$?; \
	[ $$rc -eq 1 ] && echo "$$out" | grep -q '^spinel bisect: no keyed decision changes the answer$$' || fail "wrong with every decision denied"; \
	out=$$(CULPRITS='root-elide@Lut#load:@lut' BREAKS='root-elide@Lut#load:@lut' WITH='gc-save@Lut#load' \
	       $(SPINEL) bisect $$f --oracle-cmd $$B/oracle.sh 2>&1); rc=$$?; \
	[ $$rc -eq 0 ] && [ "$$(echo "$$out" | grep '^key ' | sort | tr '\n' ' ')" = 'key gc-save@Lut#load key root-elide@Lut#load:@lut ' ] && \
	  echo "$$out" | grep -q 'not judged$$' || fail "a culprit that cannot be judged without another key"; \
	out=$$(CULPRITS='root-elide@Lut#load:@lut' BREAKS='gc-save@Lut#load' WITH='root-elide@Lut#load:@lut' \
	       $(SPINEL) bisect $$f --oracle-cmd $$B/oracle.sh 2>&1); rc=$$?; \
	[ $$rc -eq 0 ] && [ "$$(echo "$$out" | grep '^key ')" = 'key root-elide@Lut#load:@lut' ] && \
	  echo "$$out" | grep -q 'denied the program could not be judged' || fail "the rest does not build without the culprit"; \
	out=$$($(SPINEL) bisect $$f --oracle-cmd 'sleep 20 | cat' --timeout 1 2>&1); rc=$$?; \
	[ $$rc -eq 3 ] && echo "$$out" | grep -q 'could not be judged' || fail "an oracle past the time limit tells nothing"; \
	out=$$($(SPINEL) bisect $$f --expected $$f.expected 2>&1); rc=$$?; \
	[ $$rc -eq 2 ] && echo "$$out" | grep -q '^spinel bisect: nothing to bisect$$' || fail "a program that is right"; \
	out=$$($(SPINEL) bisect $$f 2>&1); rc=$$?; \
	[ $$rc -eq 1 ] && echo "$$out" | grep -q 'does the same with every keyed decision denied' || fail "no oracle, a program no decision changes"; \
	out=$$($(SPINEL) bisect $$f --oracle-cmd "{} | cmp -s - $$f.expected" 2>&1); rc=$$?; \
	[ $$rc -eq 2 ] || fail "an oracle command handed the binary"; \
	out=$$(SPINEL=$$B/fake_spinel.sh $(SPINEL) bisect $$B/fake.rb 2>&1); rc=$$?; \
	[ $$rc -eq 0 ] && [ "$$(echo "$$out" | grep '^key ')" = 'key nn-read@fake.rb:2:5:x' ] && \
	  echo "$$out" | grep -q 'does what the reference does' || fail "no oracle, one decision changes the output"; \
	out=$$(SPINEL=$$B/fake_spinel.sh $(SPINEL) bisect $$B/fake.rb --expected $$B/fake.expected 2>&1); rc=$$?; \
	[ $$rc -eq 0 ] && [ "$$(echo "$$out" | grep '^key ')" = 'key nn-read@fake.rb:2:5:x' ] && \
	  echo "$$out" | grep -q 'wrong with every keyed decision denied as well' && \
	  echo "$$out" | grep -q 'answers as it does with every keyed decision denied' && ! echo "$$out" | grep -q 'is right' || \
	  fail "wrong either way, differently"; \
	out=$$(FAKE_BREAK=1 SPINEL=$$B/fake_spinel.sh $(SPINEL) bisect $$B/fake.rb 2>&1); rc=$$?; \
	[ $$rc -eq 3 ] && echo "$$out" | grep -q '^spinel bisect: inconclusive$$' && ! echo "$$out" | grep -q '^key ' || \
	  fail "the deciding subset does not build"; \
	out=$$(FAKE_UNSTEADY=1 SPINEL=$$B/fake_spinel.sh $(SPINEL) bisect $$B/fake.rb 2>&1); rc=$$?; \
	[ $$rc -eq 3 ] && echo "$$out" | grep -q 'does not do the same twice' && ! echo "$$out" | grep -q '^key ' || \
	  fail "a program that differs from run to run"; \
	if command -v ruby >/dev/null 2>&1 && [ -x bin/spinel-diff ]; then \
	  out=$$($(SPINEL) bisect test/fixtures/diff/same.rb --cruby 2>&1); rc=$$?; \
	  [ $$rc -eq 2 ] || fail "--cruby on a program both runtimes agree on"; \
	fi; \
	out=$$($(SPINEL) bisect /nonexistent.rb 2>&1); rc=$$?; [ $$rc -eq 4 ] || fail "a missing file is the tool's own error, exit 4"; \
	out=$$($(SPINEL) bisect $$f --no-such-option 2>&1); rc=$$?; [ $$rc -eq 4 ] || fail "an unknown option, exit 4"; \
	out=$$(SPINEL=/nonexistent/spinel SPINEL_DIR= PATH=/nonexistent $(SPINEL) bisect $$f 2>&1); rc=$$?; \
	[ $$rc -eq 4 ] || fail "no compiler, exit 4"; \
	out=$$(ls -A "$$TMPDIR"); [ -z "$$out" ] || { rc=0; fail "scratch files left behind"; }; \
	rm -rf "$$TMPDIR"; \
	[ $$ok -eq 1 ] && echo "bisect-test: pass" || exit 1

# `spinel diff`, end to end, on the answers the tool has to give: a
# program both runtimes agree on (exit 0), a documented divergence (exit 1,
# exception-diff), a refusal (exit 2, compile-error), and a confirmation run
# that crashes (exit 3) or times out (exit 1). The normalization
# and the classifier have their own corpus tests (test/tools_diff_*.rb);
# this leg is the plumbing: the dispatch from `spinel diff`, the two runs,
# the report, and the scratch cleanup.
diff-test: $(SPINEL) bin/spinel-diff
	@ok=1; \
	if ! command -v ruby >/dev/null 2>&1; then echo "diff-test: skipped (needs ruby)"; exit 0; fi; \
	TMPDIR=$$(mktemp -d "$${TMPDIR:-/tmp}/spinel-difftest.XXXXXX"); export TMPDIR; \
	out=$$($(SPINEL) diff test/fixtures/diff/same.rb); rc=$$?; \
	[ $$rc -eq 0 ] && echo "$$out" | grep -q '^spinel diff: same$$' || { echo "diff-test: FAIL (same.rb: rc=$$rc)"; echo "$$out"; ok=0; }; \
	out=$$($(SPINEL) diff test/fixtures/diff/frozen_literal.rb); rc=$$?; \
	[ $$rc -eq 1 ] && echo "$$out" | grep -q '^spinel diff: exception-diff$$' && echo "$$out" | grep -q 'FrozenError' || { echo "diff-test: FAIL (frozen_literal.rb: rc=$$rc)"; echo "$$out"; ok=0; }; \
	out=$$($(SPINEL) diff test/fixtures/diff/refused.rb); rc=$$?; \
	[ $$rc -eq 2 ] && echo "$$out" | grep -q '^spinel diff: compile-error$$' || { echo "diff-test: FAIL (refused.rb: rc=$$rc)"; echo "$$out"; ok=0; }; \
	out=$$($(SPINEL) diff test/fixtures/diff/confirmation.rb -- crash); rc=$$?; \
	[ $$rc -eq 3 ] && echo "$$out" | grep -q '^spinel diff: crash$$' && echo "$$out" | grep -q 'second run).*SIGKILL' || { echo "diff-test: FAIL (confirmation crash: rc=$$rc)"; echo "$$out"; ok=0; }; \
	out=$$($(SPINEL) diff test/fixtures/diff/confirmation.rb --timeout 1 -- timeout); rc=$$?; \
	[ $$rc -eq 1 ] && echo "$$out" | grep -q '^spinel diff: timeout$$' && echo "$$out" | grep -q 'second run).*timed out' || { echo "diff-test: FAIL (confirmation timeout: rc=$$rc)"; echo "$$out"; ok=0; }; \
	$(SPINEL) diff --emit-issue "$${TMPDIR:-/tmp}/spinel-diff-test.md" test/fixtures/diff/frozen_literal.rb >/dev/null; \
	grep -q '^spinel diff: exception-diff$$' "$${TMPDIR:-/tmp}/spinel-diff-test.md" || { echo "diff-test: FAIL (--emit-issue wrote no report)"; ok=0; }; \
	rm -f "$${TMPDIR:-/tmp}/spinel-diff-test.md"; \
	ls "$${TMPDIR:-/tmp}"/spinel-diff-*.rb.* >/dev/null 2>&1 && { echo "diff-test: FAIL (scratch files left behind)"; ls "$${TMPDIR:-/tmp}"/spinel-diff-*; ok=0; }; \
	$(SPINEL) diff /nonexistent.rb >/dev/null 2>&1; [ $$? -eq 4 ] || { echo "diff-test: FAIL (a missing file is the tool's own error, exit 4)"; ok=0; }; \
	rm -rf "$$TMPDIR"; \
	[ $$ok -eq 1 ] && echo "diff-test: pass" || exit 1
gate-bench:
	+@$(MAKE) --no-print-directory bench
gate-optcarrot:
	+@$(MAKE) --no-print-directory optcarrot
gate-rubyboy:
	+@$(MAKE) --no-print-directory rubyboy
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

# ---- Install ----

PREFIX   ?= /usr/local
SPNLDIR   = $(PREFIX)/lib/spinel

# Install the compiler, the spin project tool, and the runtime.
install: all bin/spin
	install -d $(SPNLDIR)/lib
	install -m 755 $(SPINEL)            $(SPNLDIR)/spinel
	install -m 755 bin/spin             $(SPNLDIR)/spin
	@# spinel_rbs_extract is a sibling of spinel at runtime (main.c looks for it
	@# there for --rbs). spin now passes --rbs for .rbs-carrying packages, so
	@# omitting it here silently drops seeds on installed toolchains (#1792).
	@if [ -x "$(RBS_EXTRACT_BIN)" ]; then \
	  install -m 755 $(RBS_EXTRACT_BIN) $(SPNLDIR)/spinel_rbs_extract; \
	else \
	  echo "note: spinel_rbs_extract not built (RBS parser absent via 'make deps'); --rbs seeds will be unavailable in this install"; \
	fi
	install -m 644 lib/libspinel_rt.a    $(SPNLDIR)/lib/
	install -m 644 lib/libspinel_rt_mt.a $(SPNLDIR)/lib/
	install -m 644 lib/libspinel_rt_nogc.a lib/libspinel_rt_mt_nogc.a $(SPNLDIR)/lib/
	install -m 644 lib/libspinel_cext_rt.a lib/libspinel_cext_rt_mt.a $(SPNLDIR)/lib/
	install -d $(SPNLDIR)/include/ruby $(SPNLDIR)/tools/cext $(SPNLDIR)/tools/spin
	install -m 644 include/ruby.h $(SPNLDIR)/include/
	for h in include/ruby/*.h; do install -m 644 $$h $(SPNLDIR)/include/ruby/; done
	install -m 644 tools/cext/recorder.c tools/cext/recorder.h $(SPNLDIR)/tools/cext/
	install -m 644 tools/cext-record.rb tools/cext-build.rb tools/cext-extconf.rb $(SPNLDIR)/tools/
	install -m 644 tools/spin/toml.rb $(SPNLDIR)/tools/spin/
	@# Every lib/*.h is installed, derived from the tree rather than
	@# enumerated: spinel_rt.h includes what it includes, and a hand-kept
	@# list goes stale the day a new header lands -- sp_process_status.h
	@# missed it and every installed toolchain failed to compile anything
	@# (#4186).
	for h in lib/*.h; do install -m 644 $$h $(SPNLDIR)/lib/; done
	install -d $(SPNLDIR)/lib/spinel
	install -m 644 lib/spinel/runtime.h  $(SPNLDIR)/lib/spinel/
	@# The wasm32-wasi shim headers go with the runtime headers; the target's
	@# archives go too when `make wasm-rt` built them -- the --exceptions=abort
	@# one beside the default, since main.c links it for that flag (packages'
	@# _wasi.o and _wasi_noexc.o ride the packages copy below).
	install -d $(SPNLDIR)/lib/wasi/sys
	for h in lib/wasi/*.h; do install -m 644 $$h $(SPNLDIR)/lib/wasi/; done
	for h in lib/wasi/sys/*.h; do install -m 644 $$h $(SPNLDIR)/lib/wasi/sys/; done
	$(PLATFORM_INSTALL)
	@for a in $(SP_RT_WASI_LIB) $(SP_RT_WASI_NOEXC_LIB) $(SP_RT_WASI_NOEXC_REPORT_LIB); do \
	  if [ -f $$a ]; then \
	    install -d $(SPNLDIR)/lib/wasm32-wasi; \
	    install -m 644 $$a $(SPNLDIR)/lib/wasm32-wasi/; \
	  fi; \
	done
	rm -rf $(SPNLDIR)/packages
	cp -r packages $(SPNLDIR)/packages
	@# the core methods written in Ruby, spliced by the compiler beside packages/
	rm -rf $(SPNLDIR)/builtins
	cp -r builtins $(SPNLDIR)/builtins
	rm -rf $(SPNLDIR)/packages/*/build
	@# ...except a bundled extension's archives, which its declarations name
	for p in $(BUNDLED_CEXT_PKGS); do \
	  if [ -d packages/$$p/build/cext ]; then \
	    install -d $(SPNLDIR)/packages/$$p/build/cext; \
	    for a in packages/$$p/build/cext/*.a; do install -m 644 $$a $(SPNLDIR)/packages/$$p/build/cext/; done; \
	  fi; \
	done
	@# cp -r keeps each file's mode, and a package object built through
	@# sccache is 0640 whatever the umask (sccache 0.17 writes its outputs
	@# that way, on a cache hit too). Installed by root, every program
	@# requiring json, openssl, stringio, ... then failed to link for any
	@# other user (errno 13 on the .o). Everything here is read by whoever
	@# compiles, as the install -m 644 above already says for the runtime.
	chmod -R a+rX $(SPNLDIR)/packages $(SPNLDIR)/builtins
	install -d $(PREFIX)/bin
	ln -sf $(SPNLDIR)/spinel $(PREFIX)/bin/spinel
	ln -sf $(SPNLDIR)/spin   $(PREFIX)/bin/spin
	for t in $(filter-out cext-build,$(TOOL_NAMES)); do \
	  install -m 755 bin/spinel-$$t $(PREFIX)/bin/spinel-$$t; \
	done
	install -m 755 bin/spinel-cext-build $(SPNLDIR)/spinel-cext-build
	ln -sf $(SPNLDIR)/spinel-cext-build $(PREFIX)/bin/spinel-cext-build

uninstall:
	rm -f $(PREFIX)/bin/spinel $(PREFIX)/bin/spin
	for t in $(TOOL_NAMES); do rm -f $(PREFIX)/bin/spinel-$$t; done
	rm -rf $(SPNLDIR)

# ---- Clean ----

clean:
	rm -rf build/ bin/
	rm -f spinel
	rm -rf packages/*/build/cext $(BUNDLED_CEXT_LOADERS)

.PHONY: cext-compiler-test
cext-compiler-test: $(SPINEL) lib/libspinel_rt.a lib/libspinel_cext_rt.a
	@if ! command -v ruby >/dev/null 2>&1; then echo "cext-compiler-test: skipped (no ruby)"; exit 0; fi; \
	RH=$$(ruby -rrbconfig -e 'print RbConfig::CONFIG["rubyhdrdir"]'); \
	if [ ! -f "$$RH/ruby.h" ]; then echo "cext-compiler-test: skipped (no ruby.h)"; exit 0; fi; \
	CC="$(CC)" ruby test/cext/compiler-test.rb && CC="$(CC)" ruby test/cext/send-test.rb

# Threaded extensions are an opt-in runtime; ordinary MT objects stay unchanged.
build/cext-mt/%.o: lib/%.c $(RT_HDRS) lib/sp_cext.h include/ruby.h include/ruby/thread.h
	@mkdir -p $(@D)
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(MT_DEF) -DSP_CEXT -Iinclude -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@

CEXT_MT_MEMBERS = $(RT_MEMBERS) sp_cext sp_cext_exc sp_cext_bridge sp_cext_thread
lib/libspinel_cext_rt_mt.a: $(RE_MT_OBJ) $(addprefix build/cext-mt/,$(addsuffix .o,$(CEXT_MT_MEMBERS))) $(PLATFORM_MT_OBJ)
	$(AR_DET) ar rcs $@ $^

.PHONY: cext-threads-test
cext-threads-test: $(SPINEL) lib/libspinel_cext_rt.a lib/libspinel_cext_rt_mt.a
	$(CC) -O2 -DSP_CEXT -DSP_THREADS -Iinclude -Ilib test/cext/threads/lock.c lib/sp_cext_thread.c -pthread -o build/cext/cxl-lock-test
	./build/cext/cxl-lock-test
	CC="$(CC)" ruby test/cext/threads-test.rb

bin/spinel-cext-build: tools/cext-record.rb tools/cext-extconf.rb tools/spin/toml.rb tools/cext/recorder.c tools/cext/recorder.h include/ruby.h lib/libspinel_cext_rt.a lib/libspinel_cext_rt_mt.a
bin/spin: bin/spinel-cext-build
