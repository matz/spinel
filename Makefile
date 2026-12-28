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
#   make pgo          Build bin/spinel with profile-guided optimization:
#                     build instrumented, train on repository inputs
#                     (scripts/pgo-train.sh), rebuild with the profile.
#                     about 10% less compile time; the output is identical.
#                     gcc, or clang with llvm-profdata. Takes a few minutes.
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
endif

PRISM_INC    = $(PRISM_DIR)/include
PRISM_FLAGS  = -DPRISM_EXCLUDE_SERIALIZATION -DPRISM_EXCLUDE_JSON -DPRISM_EXCLUDE_PRETTYPRINT
PRISM_EXCL   = $(addprefix $(PRISM_DIR)/src/,serialize.c prettyprint.c)
PRISM_SRC    = $(filter-out $(PRISM_EXCL),$(wildcard $(PRISM_DIR)/src/*.c)) $(wildcard $(PRISM_DIR)/src/util/*.c)
PRISM_OBJ    = $(patsubst $(PRISM_DIR)/src/%.c,build/prism/%.o,$(PRISM_SRC))
PRISM_LIB    = build/libprism.a

# rbs C parser. Fetched via `make deps` from rubygems.org. Consumed by
# spinel_rbs_extract to produce a seed file for the analyzer.
RBS_VERSION ?= 4.3.0
RBS_DIR      = vendor/rbs
RBS_INC      = $(RBS_DIR)/include
RBS_SRC      = $(wildcard $(RBS_DIR)/src/*.c) $(wildcard $(RBS_DIR)/src/util/*.c)
RBS_OBJ      = $(patsubst $(RBS_DIR)/src/%.c,build/rbs/%.o,$(RBS_SRC))
RBS_LIB      = build/librbs.a

.PHONY: gap-check arch-kpi-check arch-kpi-report entry-names-check node-fields-check ty-setter-check imemo-shadow-test imemo-shadow-corpus int-min-test all hooks share-strings-test line-map-check unit-stability-test incremental-test incremental-bench gate-tool-test regexp wasm-rt wasm-test emscripten-rt emscripten-test rbs_extract rbs-test rbs-seed-test inline-rbs-test rbs-seed-extractor cident plan-check-test method-table-check timing-test shadow-check signal-default-test source-marker-test magic-comment-test repr-check-test run-scale-test gate-costs arm-check-test traits-check-test poly-cold-test bop-arity-check-test bop-features-check-test bop-callbacks-test bop-share-check-test share-spec-check bop-callbacks-check arity-spec-check runtime-gvar-check builtin-method-tables-check builtin-method-tables-regen value-edges-check value-edges-regen implied-calls-check implied-calls-regen implied-calls-test lower-rows-check node-kinds-check node-kinds-regen package-facts-check package-facts-regen boot-tables-check boot-tables-regen value-pos-test value-origin-test re-lit-test reject-test cli-opts-test link-names-test reach-test defer-refusals-test check-stores-test backtrace-test gc-minor-test thread-puts-test ext-test ext-cruby-test alloc-report-test no-bigint-test no-alloc-report-test rubyspec rubyspec-gate spin-check \ repr-diff c-costs alloc-diff \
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
# version guard is what keeps the two from drifting (#4253). It takes the
# $(SEC_FLAGS) the package's own rule compiles it with: on Windows they carry
# lib/win32's POSIX headers, without which sp_sched.h's <poll.h> is not found
# there and the package dropped out with OpenSSL installed.
#
# A static libcrypto (an OpenSSL built no-shared) brings its own needs to the
# link, dlopen(3) and pthreads, which glibc before 2.34 keeps in libdl and
# libpthread: without them on the probe's line a host whose only OpenSSL is
# static answered "no", and the package dropped out. A shared libcrypto has
# them recorded already, and the two cost nothing there. Not for a Windows
# target, a cross-build from Linux included (CC=x86_64-w64-mingw32-gcc):
# Windows has no libdl, and the probe would answer "no" there.
SP_OSSL_PROBE_LIBS := $(if $(filter Windows_NT,$(OS))$(findstring -w64-mingw32-,$(CC)),,$(if $(filter Linux,$(shell uname -s)),-ldl -lpthread))
SP_OSSL_PROBE = $(shell d=$$(mktemp -d) && printf '\043include <openssl/ssl.h>\nint main(void){return TLS_client_method()!=0;}\n' > $$d/p.c 2>/dev/null && $(CC) $(1) $$d/p.c -lssl -lcrypto $(SP_OSSL_PROBE_LIBS) -o $$d/p >/dev/null 2>&1 && $(CC) $(1) $(SEC_FLAGS) -fsyntax-only -Ilib -Ipackages/openssl packages/openssl/sp_openssl.c >/dev/null 2>&1 && echo yes; rm -rf $$d)
OPENSSL_AVAILABLE := $(call SP_OSSL_PROBE,)
ifneq ($(OPENSSL_AVAILABLE),yes)
# `brew --prefix` first: it knows a non-default HOMEBREW_PREFIX, which the
# default pair below does not. The pair is the fallback for a host with
# the install but without brew on PATH (a CI image that untars it, say).
# There too openssl@3 comes first, then the unversioned keg, then the last
# versioned one: a host can have openssl@4 and no openssl@3.
HOMEBREW_PREFIXES := /opt/homebrew /usr/local
OPENSSL_PREFIX := $(firstword $(wildcard \
    $(shell brew --prefix openssl@3 2>/dev/null) \
    $(shell brew --prefix openssl 2>/dev/null) \
    $(HOMEBREW_PREFIXES:%=%/opt/openssl@3) \
    $(HOMEBREW_PREFIXES:%=%/opt/openssl)) \
    $(foreach p,$(HOMEBREW_PREFIXES),$(lastword $(sort $(wildcard $(p)/opt/openssl@*)))))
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
BUNDLED_NATIVE_OBJS = packages/json/sp_json.o packages/stringio/sp_stringio.o packages/strscan/sp_strscan.o packages/base64/sp_base64.o packages/tmpdir/sp_tmpdir.o packages/etc/sp_etc.o packages/syslog/sp_syslog.o packages/fcntl/sp_fcntl.o packages/rbconfig/sp_rbconfig.o packages/zlib/sp_zlib.o packages/pty/sp_pty.o
ifeq ($(OPENSSL_AVAILABLE),yes)
# (the libcrypto half and the libssl half, which a program links only when it
# calls into it: see native_module_on_call in src/codegen.c)
BUNDLED_NATIVE_OBJS += packages/openssl/sp_openssl.o packages/openssl/sp_openssl_ssl.o
endif
# Only the OpenSSL path above is recorded in the compiler. A build of
# bin/spinel alone needs neither the ffi package nor the sqlite3 extension.
ifneq ($(MAKECMDGOALS),$(SPINEL))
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
# unbuilt with no word of it (#12868). PLATFORM_FLAGS: on Windows, the
# headers of the shim (lib/win32), which sp_ffi.c reads through sp_sched.h.
FFI_AVAILABLE := $(shell d=build/.ffi-probe && mkdir -p $$d && printf 'int main(void){return 0;}\n' > $$d/p.c 2>/dev/null && $(CC) $$d/p.c $(if $(LIBFFI_LIBDIR),-L$(LIBFFI_LIBDIR)) -lffi -o $$d/p >/dev/null 2>&1 && $(CC) $(LIBFFI_CPPFLAGS) $(PLATFORM_FLAGS) -fsyntax-only -Ilib -Ipackages/ffi packages/ffi/sp_ffi.c >/dev/null 2>&1 && echo yes; rm -f build/.ffi-probe/p build/.ffi-probe/p.c)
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
ifneq ($(MAKECMDGOALS),$(SPINEL))
SQLITE3_CFLAGS := $(shell pkg-config --cflags sqlite3 2>/dev/null)
SQLITE3_LIBS := $(shell pkg-config --libs sqlite3 2>/dev/null || echo -lsqlite3)
SQLITE3_AVAILABLE := $(shell d=$$(mktemp -d) && printf '\043include <sqlite3.h>\nint main(void){return sqlite3_libversion_number()==0;}\n' > $$d/p.c 2>/dev/null && $(CC) $(SQLITE3_CFLAGS) $$d/p.c $(SQLITE3_LIBS) -o $$d/p >/dev/null 2>&1 && echo yes; rm -rf $$d)
endif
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
all: regexp $(SPINEL) $(RBS_EXTRACT_TARGET) tools $(BUNDLED_NATIVE_OBJS) $(BUNDLED_NATIVE_MT_OBJS) lib/spinel_rt_responds_generated.h $(BUNDLED_CEXT_STAMPS) lib/pch/.written

# ---- Dependencies ----
deps: vendor/prism/include/prism/diagnostic.h vendor/rbs/include/rbs/parser.h

# Where the two gems are fetched from. A rubygems.org mirror (one that serves
# /gems/NAME-VERSION.gem) can stand in: make deps GEMS_URL=https://mirror.example
GEMS_URL ?= https://rubygems.org
# The same inside a recipe's single quotes, and for the messages, which do not
# print a URL that may hold a user:password@.
GEMS_URL_SH = $(subst ','\'',$(GEMS_URL))
GEMS_URL_SHOWN = $(if $(findstring @,$(GEMS_URL)),GEMS_URL,$(GEMS_URL_SH))

# Download the pre-built Prism gem from rubygems.org and extract its C
# sources (the .gem ships the generated headers -- no rake/bundler needed).
vendor/prism/include/prism/diagnostic.h:
	@mkdir -p vendor/prism
	@echo 'Fetching prism v$(PRISM_VERSION) from $(GEMS_URL_SHOWN)...'
	@tmpdir=$$(mktemp -d); \
	 if curl -fsSL -o $$tmpdir/prism-$(PRISM_VERSION).gem '$(GEMS_URL_SH)/gems/prism-$(PRISM_VERSION).gem' && \
	    tar -xf $$tmpdir/prism-$(PRISM_VERSION).gem -C $$tmpdir data.tar.gz && \
	    tar -xzf $$tmpdir/data.tar.gz -C vendor/prism; then rm -rf $$tmpdir; \
	 else rm -rf $$tmpdir; rm -f $@; \
	   echo 'Error: could not fetch or unpack $(GEMS_URL_SHOWN)/gems/prism-$(PRISM_VERSION).gem.'; \
	   echo "  Set GEMS_URL to a rubygems.org mirror, or put the gem's C sources"; \
	   echo "  (include/ and src/ of prism v$(PRISM_VERSION)) in vendor/prism."; \
	   exit 1; fi
	@test -f $@ && echo "prism v$(PRISM_VERSION) ready at vendor/prism"

# Same shape: download the rbs gem and extract its bundled C parser.
vendor/rbs/include/rbs/parser.h:
	@mkdir -p vendor/rbs
	@echo 'Fetching rbs v$(RBS_VERSION) from $(GEMS_URL_SHOWN)...'
	@tmpdir=$$(mktemp -d); \
	 if curl -fsSL -o $$tmpdir/rbs-$(RBS_VERSION).gem '$(GEMS_URL_SH)/gems/rbs-$(RBS_VERSION).gem' && \
	    tar -xf $$tmpdir/rbs-$(RBS_VERSION).gem -C $$tmpdir data.tar.gz && \
	    tar -xzf $$tmpdir/data.tar.gz -C vendor/rbs; then rm -rf $$tmpdir; \
	 else rm -rf $$tmpdir; rm -f $@; \
	   echo 'Error: could not fetch or unpack $(GEMS_URL_SHOWN)/gems/rbs-$(RBS_VERSION).gem.'; \
	   echo "  Set GEMS_URL to a rubygems.org mirror, or put the gem's C sources"; \
	   echo "  (include/ and src/ of rbs v$(RBS_VERSION)) in vendor/rbs."; \
	   exit 1; fi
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

# Run Ruby after exporting the library search paths it may need.
ifeq ($(origin PRISM_DIR),undefined)
  PRISM_DIR := $(shell ruby -rprism -e 'puts $$LOADED_FEATURES.grep(/prism/).first.sub(%r{/lib/.*}, "")' 2>/dev/null)
endif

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

build/prism/.flags: FORCE
	@mkdir -p build/prism
	@t=$@.tmp.$$$$; \
	printf '%s\n%s\n' '$(PRISM_FLAGS)' '$(PRISM_OBJ)' > $$t; \
	if cmp -s $$t $@; then rm -f $$t; else mv $$t $@; fi

build/libprism.a: $(PRISM_OBJ) build/prism/.flags
	@mkdir -p build
	@rm -f $@
	$(AR_DET) ar rcs $@ $(PRISM_OBJ)

build/prism/%.o: $(PRISM_DIR)/src/%.c build/prism/.flags
	@mkdir -p $(dir $@)
	$(CC) -c $(COPT) $(PRISM_FLAGS) -I$(PRISM_INC) -I$(PRISM_DIR)/src $< -o $@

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

SPINEL_HDRS = src/cext_bridge.h src/builtin_ops.h src/implicit_calls.h src/codegen_call_arms.h src/builtin_names.h lib/sp_builtin_classes.h lib/sp_errno_names.h lib/sp_kernel_private.h src/call_plan.h src/value_pos.h src/value_origin.h src/implied_calls.h src/node_kinds.inc src/well_known_syms.inc src/codegen_poly.h src/repr.h src/holder.h src/node_table.h src/codegen.h src/codegen_internal.h src/types.h src/compiler.h src/analyze.h src/analyze_internal.h src/ffi_spec.h src/csplit.h src/ct_value.h src/ct_eval.h src/sp_buf.h src/sp_strtab.h src/sp_strlist.h $(PLATFORM_HDRS)
# These tables are included by a single translation unit in each build.
SPINEL_OBJ_DIRS := build/csrc build/csrc-work build/csrc-trace build/csrc-san
$(addsuffix /builtin_names.o,$(SPINEL_OBJ_DIRS)): src/builtin_arity.inc src/builtin_method_tables.inc src/core_class_methods.inc src/core_singleton_methods.inc src/package_facts.inc
$(addsuffix /builtin_ops.o,$(SPINEL_OBJ_DIRS)) build/csrc/builtin_ops-share-check.o: src/builtin_callbacks.inc src/builtin_name_traits.inc src/builtin_share_pure.inc src/builtin_zero_ops.inc
$(addsuffix /implied_calls.o,$(SPINEL_OBJ_DIRS)): src/implied_calls.inc
$(addsuffix /types.o,$(SPINEL_OBJ_DIRS)): src/ty_traits.inc
$(addsuffix /value_pos.o,$(SPINEL_OBJ_DIRS)): src/value_pos_arms.inc src/value_pos_edges.inc

build/csrc/analyze_desugar.o build/csrc-work/analyze_desugar.o build/csrc/codegen_call.o build/csrc-work/codegen_call.o: $(wildcard src/*_method_names.inc)
SPINEL_OBJ  = build/csrc/node_table.o build/csrc/types.o build/csrc/sp_buf.o build/csrc/compiler.o \
               build/csrc/analyze_narrow_int.o \
               build/csrc/ffi_spec.o build/csrc/ct_value.o build/csrc/ct_eval.o build/csrc/analyze_ct.o build/csrc/analyze_supermaker.o build/csrc/analyze_unused_block.o \
               build/csrc/analyze_narrow.o \
               build/csrc/analyze.o build/csrc/analyze_util.o build/csrc/analyze_infer.o build/csrc/analyze_infer_recv.o build/csrc/analyze_desugar_sce.o build/csrc/analyze_capture.o build/csrc/analyze_ie.o \
               build/csrc/analyze_desugar_masgn.o build/csrc/analyze_core_extend.o \
               build/csrc/analyze_cext.o build/csrc/analyze_scope.o build/csrc/analyze_pass.o build/csrc/analyze_desugar.o build/csrc/analyze_nil.o build/csrc/analyze_presence.o build/csrc/refine.o build/csrc/analyze_raise.o build/csrc/analyze_cls.o build/csrc/analyze_arm.o build/csrc/analyze_const.o build/csrc/analyze_program.o build/csrc/analyze_elab.o build/csrc/analyze_lower.o build/csrc/analyze_rbs.o build/csrc/repr.o build/csrc/holder.o build/csrc/codegen.o build/csrc/codegen_util.o build/csrc/ty_traits_check.o \
               build/csrc/analyze_unset.o \
               build/csrc/codegen_fold.o build/csrc/codegen_call.o build/csrc/codegen_call_ctor.o build/csrc/codegen_call_lazy.o build/csrc/codegen_call_nil.o build/csrc/codegen_call_poly.o build/csrc/codegen_call_method.o build/csrc/codegen_call_io.o build/csrc/codegen_call_kernel.o build/csrc/codegen_call_exception.o build/csrc/codegen_call_module.o build/csrc/codegen_call_string.o build/csrc/codegen_call_class.o build/csrc/codegen_dsend.o build/csrc/codegen_call_operator.o build/csrc/codegen_call_object.o build/csrc/codegen_ops.o build/csrc/codegen_call_concurrency.o build/csrc/codegen_call_numeric.o build/csrc/codegen_call_hash.o build/csrc/codegen_call_array.o build/csrc/codegen_view.o build/csrc/builtin_ops.o build/csrc/builtin_names.o build/csrc/codegen_call_recv.o build/csrc/codegen_iter.o build/csrc/call_plan.o build/csrc/value_pos.o build/csrc/value_origin.o build/csrc/implied_calls.o build/csrc/implicit_calls.o build/csrc/codegen_poly_plan.o build/csrc/codegen_str.o \
               build/csrc/analyze_array_or_nil.o \
               build/csrc/codegen_expr.o build/csrc/codegen_stmt.o build/csrc/csplit.o build/csrc/main.o
SPINEL_OBJ  += build/csrc/codegen_call_refl.o
# The decision registry (--decisions, --decisions-log; `make decisions-test`).
SPINEL_HDRS += src/decide.h
SPINEL_OBJ  += build/csrc/decide.o
# Strict parameter analysis.
SPINEL_OBJ  += build/csrc/analyze_strict.o
# --method-table-check: the reads of the method tables made outside call_target.
SPINEL_HDRS += src/method_table_check.h
SPINEL_OBJ  += build/csrc/method_table_check.o
# Lowering of respond_to? calls and probes.
SPINEL_OBJ  += build/csrc/analyze_desugar_respond_to.o
# The operand-order record (order_plan.c; --dump-order).
SPINEL_HDRS += src/order_plan.h
SPINEL_OBJ  += build/csrc/order_plan.o
# Call-graph cycle, pure-region, chunked-loop, and no-collection plans.
SPINEL_HDRS += src/poll_plan.h
SPINEL_OBJ  += build/csrc/poll_plan.o
# FFI callback emission.
SPINEL_OBJ  += build/csrc/codegen_call_ffi.o
# --incremental: the hashes that name a unit and key its cached object.
SPINEL_HDRS += src/sha256.h
SPINEL_OBJ  += build/csrc/sha256.o
# --incremental's native step: preprocess, split into units, build.
SPINEL_HDRS += src/unit_cache.h src/pre_const.h
SPINEL_OBJ  += build/csrc/unit_cache.o build/csrc/pre_const.o
# Instrumented builds still use the shared header list.
SPINEL_HDRS += src/ast_build.h src/timing.h

build/csrc:
	@mkdir -p build/csrc

# -MF names the depfile outright. sccache's direct mode (on in CI) writes
# only the object on a hit when the depfile name is left to the compiler,
# so the object has no .d and the rule below rebuilds it in every later make
# (the CI test step recompiled 13 to 75 compiler objects at its own OPT).
SPINEL_DEPFLAGS = -MMD -MP -MF $(@:.o=.d)

# -Werror=return-type: a compiler function that falls off its end returns
# garbage under -O2, and the CFLAGS this is built with may turn the warning
# off (-Wno-all); a moved rule once lost its last return this way.
# -Werror=implicit-function-declaration: -Wno-all also silences the
# diagnostic for a call no included header declares. Such a call compiles
# as `int f()`, which cuts a pointer result and is a signature mismatch at a
# wasm link; calls like this came back within weeks of #10241 declaring
# them all. The rules below for spinel_parse.c, rbs_map.c and
# re_lit_check.c carry it too.
build/csrc/%.o: src/%.c | build/csrc
	$(CC) $(CFLAGS) $(SPINEL_DEPFLAGS) -Werror=return-type -Werror=implicit-function-declaration -Isrc -Ibuild/csrc -I$(PRISM_INC) -c $< -o $@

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
# there so its `spinel --version` names the build it is. The file wins over git:
# an archive unpacked inside another repository must not take that
# repository's revision.
build/csrc/spinel_rev.h: FORCE | build/csrc
	@if [ -f .spinel-dist ]; then r=$$(sed -n 1p .spinel-dist); d=$$(sed -n 2p .spinel-dist); \
	else r=$$(git rev-parse --short HEAD 2>/dev/null); \
	  d=$$(git describe --tags --match '[0-9][0-9][0-9][0-9].[0-9][0-9].[0-9][0-9]' \
	         --match '[0-9][0-9][0-9][0-9].[0-9][0-9].[0-9][0-9].[0-9]*' 2>/dev/null); fi; \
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
lib/spinel_rt_responds_generated.h: src/builtin_ops.c src/builtin_zero_ops.inc src/core_class_methods.inc src/core_singleton_methods.inc src/builtin_method_tables.inc tools/gen_respond_to_tables.rb tools/builtin_row_gen.rb lib/sp_poly_cold.c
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
	  { grep -hwoE 'sp_[a-zA-Z][a-zA-Z0-9_]*' $$src 2>/dev/null \
    | sed 's/^sp_//' | cut -d_ -f1 | grep -v '^cext$$'; echo rb; } \
	    | sort -u | sed 's/.*/  "&",/'; \
	  echo "  NULL"; echo "};"; } > $$t; \
	if cmp -s $$t $@; then rm -f $$t; else mv $$t $@; fi

build/csrc/codegen_util.o: build/csrc/sp_rt_names.h

FORCE:

export SP_RBS_CFG = $(INLINE_RBS_CFLAGS)
build/csrc/.rbs-cfg: FORCE | build/csrc
	@t=$@.tmp.$$$$; \
	printf '%s\n' "$$SP_RBS_CFG" > $$t; \
	if cmp -s $$t $@; then rm -f $$t; else mv $$t $@; fi

SP_PARSE_HDRS = src/node_kinds.inc src/well_known_syms.inc src/builtin_names.h src/spinel_parse_internal.h src/ct_value.h src/pre_const.h src/node_table.h src/types.h $(PLATFORM_HDRS)
SP_PARSE_COMMON_OBJ = build/csrc/spinel_parse.o build/csrc/prism_eval.o build/csrc/sp_snippet.o build/csrc/parse_errors.o
SP_PARSE_OBJ = $(SP_PARSE_COMMON_OBJ) build/csrc/inline_rbs.o
SP_PARSE_NO_RBS_OBJ = $(SP_PARSE_COMMON_OBJ) build/csrc/inline_rbs_no_rbs.o

build/csrc/spinel_parse.o: src/boot_tables.inc
$(SP_PARSE_COMMON_OBJ): build/csrc/%.o: src/%.c $(PRISM_LIB) | build/csrc
	$(CC) $(CFLAGS) $(SPINEL_DEPFLAGS) -Werror=return-type -Werror=implicit-function-declaration $(PRISM_FLAGS) -Isrc -I$(PRISM_INC) -c $< -o $@
build/csrc/inline_rbs.o: src/inline_rbs.c $(PRISM_LIB) build/csrc/.rbs-cfg $(wildcard $(RBS_INC)/rbs/parser.h) | build/csrc
	$(CC) $(CFLAGS) $(SPINEL_DEPFLAGS) -Werror=return-type -Werror=implicit-function-declaration $(PRISM_FLAGS) -Isrc -I$(PRISM_INC) $(INLINE_RBS_CFLAGS) -c $< -o $@
build/csrc/rbs_map.o: src/rbs_map.c | build/csrc
	$(CC) -c $(CFLAGS) $(SPINEL_DEPFLAGS) -Werror=implicit-function-declaration -I$(RBS_INC) src/rbs_map.c -o $@

# Exercise the fallback even when vendor/rbs is present, without replacing
# the inline RBS object used by the ordinary compiler.
SPINEL_NO_RBS = build/spinel-no-rbs
build/csrc/inline_rbs_no_rbs.o: src/inline_rbs.c $(PRISM_LIB) | build/csrc
	$(CC) $(CFLAGS) $(SPINEL_DEPFLAGS) -Werror=return-type -Werror=implicit-function-declaration $(PRISM_FLAGS) -Isrc -I$(PRISM_INC) -U SPINEL_INLINE_RBS -c $< -o $@

# Rebuild objects missing their header list once, including pre-depfile builds.
# Clang can write the .d after the .o, so only its absence matters here.
SPINEL_DEP_OBJS := $(SPINEL_OBJ) $(SP_PARSE_OBJ) build/csrc/inline_rbs_no_rbs.o build/csrc/rbs_map.o
SPINEL_DEPS := $(wildcard $(SPINEL_DEP_OBJS:.o=.d))
$(filter-out $(SPINEL_DEPS:.d=.o),$(SPINEL_DEP_OBJS)): FORCE
-include $(SPINEL_DEPS)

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

$(SPINEL_NO_RBS): $(SPINEL_OBJ) $(SP_PARSE_NO_RBS_OBJ) build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(PLATFORM_OBJ)
	$(CC) $(CFLAGS) $(SPINEL_OBJ) $(SP_PARSE_NO_RBS_OBJ) build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(PLATFORM_OBJ) $(PLATFORM_LIBS) -lm $(LDFLAGS) $(SPINEL_LDFLAGS) -o $@

# ---- Profile-guided build of the compiler (make pgo) ----
#
# Only bin/spinel changes: the runtime libraries and the programs Spinel
# compiles are not built here. The compiler's objects are rebuilt twice, so
# `make pgo` starts from a clean compiler tree and takes about three builds'
# worth of time. PGO_CC=... names the compiler if CC is not a plain gcc/clang.
PGO_DIR  = $(CURDIR)/build/pgo
PGO_IS_CLANG := $(findstring clang,$(shell $(CC) --version 2>/dev/null))
ifneq ($(PGO_IS_CLANG),)
PGO_GEN  = -fprofile-instr-generate=$(PGO_DIR)/spinel-%p.profraw
PGO_USE  = -fprofile-instr-use=$(PGO_DIR)/spinel.profdata
PGO_MERGE = $(or $(shell command -v llvm-profdata 2>/dev/null),$(shell xcrun -f llvm-profdata 2>/dev/null))
else
PGO_GEN  = -fprofile-generate=$(PGO_DIR)
PGO_USE  = -fprofile-use=$(PGO_DIR) -fprofile-correction -Wno-missing-profile
PGO_MERGE =
endif
# The regexp engine and (on Windows) the platform shim go into the runtime
# libraries too, so the compiler's PGO copies of them are built apart, in
# $(PGO_OBJ), and the runtime's own objects are left as they are.
PGO_OBJ = build/pgo-obj
PGO_RE_OBJ = $(patsubst lib/regexp/%.c,$(PGO_OBJ)/regexp/%.o,$(RE_SRC))
PGO_PLATFORM_OBJ = $(patsubst build/%,$(PGO_OBJ)/%,$(PLATFORM_OBJ))
$(PGO_OBJ)/regexp/%.o: lib/regexp/%.c $(RE_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) $(SEC_FLAGS) $(RE_CASE_FLAGS) $(RT_WERROR) -Ilib/regexp -Ilib/regexp/shim $< -o $@
$(PGO_OBJ)/win32/%.o: lib/win32/%.c $(PLATFORM_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) $(SEC_FLAGS) $< -o $@
# Objects of the compiler (src/, Prism, rbs, the PGO copies above) and the binary.
PGO_CLEAN = rm -rf build/csrc build/prism build/libprism.a $(PGO_OBJ) build/rbs build/librbs.a bin/spinel spinel
# Each phase's flags go through OPT as well as COPT: an OPT given on the
# command line replaces `OPT ?= $(COPT)`, and CFLAGS (src/ and the link) reads OPT.
PGO_SUBMAKE = $(MAKE) --no-print-directory $(SPINEL) RE_OBJ="$(PGO_RE_OBJ)" PLATFORM_OBJ="$(PGO_PLATFORM_OBJ)"

.PHONY: pgo
pgo:
	@if [ -z "$(PGO_IS_CLANG)" ] && ! $(CC) --version 2>/dev/null | grep -qi 'gcc\|free software'; then echo "pgo: unsupported compiler $(CC)"; exit 1; fi
	@if [ -n "$(PGO_IS_CLANG)" ] && [ -z "$(PGO_MERGE)" ]; then echo "pgo: clang needs llvm-profdata"; exit 1; fi
	rm -rf $(PGO_DIR); mkdir -p $(PGO_DIR)
	$(PGO_CLEAN)
	$(PGO_SUBMAKE) COPT="$(COPT) $(PGO_GEN)" OPT="$(OPT) $(PGO_GEN)"
	sh scripts/pgo-train.sh $(SPINEL)
	@if [ -n "$(PGO_MERGE)" ]; then $(PGO_MERGE) merge -o $(PGO_DIR)/spinel.profdata $(PGO_DIR)/*.profraw; fi
	$(PGO_CLEAN)
	$(PGO_SUBMAKE) COPT="$(COPT) $(PGO_USE)" OPT="$(OPT) $(PGO_USE)"

$(SPINEL): $(SPINEL_OBJ) $(SP_PARSE_OBJ) build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(INLINE_RBS_LIBS) $(PLATFORM_OBJ)
	@mkdir -p bin
	$(CC) $(CFLAGS) $(SPINEL_OBJ) $(SP_PARSE_OBJ) build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(INLINE_RBS_LIBS) $(PLATFORM_OBJ) $(PLATFORM_LIBS) -lm $(LDFLAGS) $(SPINEL_LDFLAGS) -o $@
	@# Dev convenience: a repo-root `./spinel` pointing at the built binary
	@# (the installed command is `spinel` too). Best-effort; gitignored.
	@ln -sf $@ spinel 2>/dev/null || cp $@ spinel 2>/dev/null || true

# The compiler again with SP_WORK_COUNT: every node access counts one unit and
# the total is printed at exit (see NT_WORK in src/node_table.h). Only the
# scaling test uses it; -O1 because the count does not depend on optimization.
SPINEL_WORK = build/spinel-work
# The count is run with address-space randomization off where the system
# can (setarch -R): a few caches key on addresses, so with it on the same
# compile counted up to a few thousand units apart, which moved the ratios
# that compare small differences (block conditions: about 15000 units at 2x)
# past their limits. The generated C does not depend on it.
SPINEL_WORK_RUN = $(shell setarch $$(uname -m) -R true >/dev/null 2>&1 && echo "setarch $$(uname -m) -R") $(SPINEL_WORK)
SPINEL_WORK_OBJ = $(patsubst build/csrc/%.o,build/csrc-work/%.o,$(SPINEL_OBJ))
build/csrc-work/%.o: src/%.c $(SPINEL_HDRS) | build/csrc
	@mkdir -p build/csrc-work
	$(CC) $(CFLAGS) -O1 -DSP_WORK_COUNT -Isrc -Ibuild/csrc -I$(PRISM_INC) -c $< -o $@
# the generated headers, as for the plain objects above: without the second,
# `make build/spinel-work` (or `make scale-test`) in a fresh tree compiled
# codegen_util.c before sp_rt_names.h existed and stopped
build/csrc-work/main.o: build/csrc/spinel_rev.h
build/csrc-work/codegen_util.o: build/csrc/sp_rt_names.h
$(SPINEL_WORK): $(SPINEL_WORK_OBJ) $(SP_PARSE_OBJ) build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(INLINE_RBS_LIBS)
	$(CC) $(CFLAGS) $(SPINEL_WORK_OBJ) $(SP_PARSE_OBJ) build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(INLINE_RBS_LIBS) $(PLATFORM_LIBS) -lm $(LDFLAGS) -o $@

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
	$(CC) $(CFLAGS) -O1 -finstrument-functions -DSP_EMIT_TRACE -Isrc -Ibuild/csrc -I$(PRISM_INC) -c $< -o $@
build/csrc-trace/main.o: build/csrc/spinel_rev.h
build/csrc-trace/codegen_util.o: build/csrc/sp_rt_names.h
build/csrc-trace/analyze_desugar.o build/csrc-trace/codegen_call.o: $(wildcard src/*_method_names.inc)
# backtrace(3) is libexecinfo's on the BSDs (not for a Windows target, common.mk's test), for a link
# of the runtime archive outside bin/spinel (add_host_libs adds it there)
HOST_UNAME := $(shell uname -s)
PLATFORM_LIBS += $(if $(filter Windows_NT,$(OS))$(findstring -w64-mingw32-,$(CC)),,$(if $(filter FreeBSD NetBSD OpenBSD,$(HOST_UNAME)),-lexecinfo))
# dladdr is libdl's before glibc 2.34
SPINEL_TRACE_LIBS = $(if $(filter Linux,$(shell uname -s)),-ldl)
# dlopen for the ext tests' hosts: libdl, which OpenBSD and NetBSD have none of (libc's)
DL_LIBS = $(if $(filter OpenBSD NetBSD,$(HOST_UNAME)),,-ldl)
# a line's trailing CR dropped: sed's \r is a GNU extension (OpenBSD's reads
# it as r), so the CR comes from printf
STRIP_CR = LC_ALL=C sed "s/$$(printf "\r")\$$//"
$(SPINEL_TRACE): $(SPINEL_TRACE_OBJ) $(SP_PARSE_OBJ) build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(INLINE_RBS_LIBS) $(PLATFORM_OBJ)
	$(CC) $(CFLAGS) $(SPINEL_TRACE_OBJ) $(SP_PARSE_OBJ) build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(INLINE_RBS_LIBS) $(PLATFORM_OBJ) $(PLATFORM_LIBS) -lm $(LDFLAGS) $(SPINEL_LDFLAGS) $(SPINEL_TRACE_LIBS) -o $@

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
	$(CC) $(CFLAGS) $(SAN_FLAGS) -Isrc -Ibuild/csrc -I$(PRISM_INC) -c $< -o $@
build/csrc-san/main.o: build/csrc/spinel_rev.h
build/csrc-san/codegen_util.o: build/csrc/sp_rt_names.h
SP_PARSE_SAN_COMMON_OBJ = $(patsubst build/csrc/%.o,build/csrc-san/%.o,$(SP_PARSE_COMMON_OBJ))
SP_PARSE_SAN_OBJ = $(SP_PARSE_SAN_COMMON_OBJ) build/csrc-san/inline_rbs.o
build/csrc-san/spinel_parse.o: src/boot_tables.inc
$(SP_PARSE_SAN_COMMON_OBJ): build/csrc-san/%.o: src/%.c $(SP_PARSE_HDRS) $(PRISM_LIB) | build/csrc
	@mkdir -p build/csrc-san
	$(CC) $(CFLAGS) $(SAN_FLAGS) -Werror=return-type -Werror=implicit-function-declaration $(PRISM_FLAGS) -Isrc -I$(PRISM_INC) -c $< -o $@
build/csrc-san/inline_rbs.o: src/inline_rbs.c src/rbs_map.h $(SP_PARSE_HDRS) $(PRISM_LIB) build/csrc/.rbs-cfg $(wildcard $(RBS_INC)/rbs/parser.h) | build/csrc
	@mkdir -p build/csrc-san
	$(CC) $(CFLAGS) $(SAN_FLAGS) -Werror=return-type -Werror=implicit-function-declaration $(PRISM_FLAGS) -Isrc -I$(PRISM_INC) $(INLINE_RBS_CFLAGS) -c $< -o $@
$(SPINEL_SAN): $(SPINEL_SAN_OBJ) $(SP_PARSE_SAN_OBJ) build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(INLINE_RBS_LIBS)
	$(CC) $(CFLAGS) $(SAN_FLAGS) $(SPINEL_SAN_OBJ) $(SP_PARSE_SAN_OBJ) build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(INLINE_RBS_LIBS) $(PLATFORM_LIBS) -lm $(LDFLAGS) -o $@

.PHONY: san-check
san-check: $(SPINEL_SAN)
	@tools/san_check.sh

# The call plan's frame grows its parent map as it places the nodes appended
# since it was made, and a question asked inside the frame may hold the map
# it read across another that places one (elab_call_window around
# the run points, a climb around a block's run: lr_plan_par_fit). A map freed
# when it moved was read as another allocation's: on glibc a climb took a
# node for its own parent and the fixpoint never ended. SPINEL_ELAB_MOVE=1
# moves the map at every placement, so a holder reads one it moved from
# whatever the program's size, and the sanitizers stop the compile if that
# one was freed. The programs are ones whose questions inside the frame
# place nodes (a required library's appended ones). Not a gate leg, as
# san-check is not: the build takes minutes.
ELAB_MOVE_SAN_PROGRAMS = test/elab_plan_parents_move.rb test/user_to_json_nested.rb test/require_value_line_numbers.rb
.PHONY: elab-move-san-test
elab-move-san-test: $(SPINEL_SAN)
	@SPINEL_ELAB_MOVE=1 tools/san_check.sh $(ELAB_MOVE_SAN_PROGRAMS) && echo "elab-move-san-test: OK"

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
# GCC 16 at -O2 turns a call through a function pointer loaded from a structure
# into a direct reference to the function it guesses is stored there. The
# reference holds the function's section in the link: through a Hash's default
# proc, the startup hook sp_json_symbolize kept boxed equality and its Bignum
# arm in a program that uses neither (test/small-target/no_bigint_boxed.rb:
# 652 KB of text with --no-bigint, 353 without the references).
# Empty for a compiler that does not take the option.
RT_NO_SPEC_CALLS := $(shell $(CC) -Werror -fno-speculatively-call-stored-functions -x c -c /dev/null -o /dev/null >/dev/null 2>&1 && echo -fno-speculatively-call-stored-functions)
# On every object of the host's runtime, and on none built by emcc or for WASI.
RT_WERROR = -Werror=implicit-function-declaration -Werror=return-type $(RT_NO_SPEC_CALLS)

build/regexp/%.o: lib/regexp/%.c $(RE_HDRS)
	@mkdir -p build/regexp
	$(CC) -c $(COPT) $(SEC_FLAGS) $(RE_CASE_FLAGS) $(RT_WERROR) -Ilib/regexp -Ilib/regexp/shim $< -o $@

# A clean tree's wildcard cannot see the generated header yet.
RT_HDRS = $(wildcard lib/*.h lib/*.inc lib/regexp/*.h lib/regexp/*.inc lib/regexp/shim/*.h lib/regexp/shim/mruby/*.h) $(PLATFORM_HDRS) lib/spinel_rt_responds_generated.h

# Wait for the generated header even before depfiles exist. The depfiles
# add it as a normal prerequisite for objects that include it.
build/%.o: lib/%.c | lib/spinel_rt_responds_generated.h
	@mkdir -p build
	$(CC) -c $(COPT) $(SPINEL_DEPFLAGS) -Wno-all $(SEC_FLAGS) $(RT_WERROR) -Ilib $< -o $@


# Bundled carried-C spin packages (Path B): compiled standalone, NOT into the
# runtime archive, and linked on demand only when the program requires them
# (native_obj markers -> src/main.c). Package C compiles against the stable
# spinel/runtime.h ABI (-Ilib) plus its own package headers. BUNDLED_NATIVE_OBJS
# is defined near the top (before `all`, whose prereqs expand at parse time).
# openssl and ffi are built into BUNDLED_NATIVE_OBJS only when their system
# headers are probed available; their rules remain defined for explicit targets.
PKG_NATIVE_HDRS = lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_compat.h lib/sp_setjmp.h
PKG_CPPFLAGS_openssl = $(OPENSSL_CPPFLAGS)
PKG_CPPFLAGS_ffi = $(LIBFFI_CPPFLAGS)
PKG_NATIVE_PKGS = json openssl ffi stringio strscan base64 tmpdir etc syslog fcntl rbconfig pty zlib
define PKG_OBJ_RULES
packages/$(1)/sp_$(1).o: packages/$(1)/sp_$(1).c $$(wildcard packages/$(1)/*.h) $$(PKG_NATIVE_HDRS)
	$$(CC) -c $$(COPT) -Wno-all $$(SEC_FLAGS) $$(RT_WERROR) $$(PKG_CPPFLAGS_$(1)) -Ilib -Ipackages/$(1) $$< -o $$@
packages/$(1)/sp_$(1)_mt.o: packages/$(1)/sp_$(1).c $$(wildcard packages/$(1)/*.h) $$(PKG_NATIVE_HDRS)
	$$(CC) -c $$(COPT) -Wno-all $$(SEC_FLAGS) $$(RT_WERROR) $$(PKG_MT_FLAGS) $$(PKG_CPPFLAGS_$(1)) -Ilib -Ipackages/$(1) $$< -o $$@
endef
$(foreach p,$(PKG_NATIVE_PKGS),$(eval $(call PKG_OBJ_RULES,$(p))))
# A package's further C file, packages/<p>/sp_<p>_<part>.c, built the same
# four ways as the package's own (openssl's libssl half, sp_openssl_ssl.c)
define PKG_PART_RULES
packages/$(1)/sp_$(1)_$(2).o: packages/$(1)/sp_$(1)_$(2).c $$(wildcard packages/$(1)/*.h) $$(PKG_NATIVE_HDRS)
	$$(CC) -c $$(COPT) -Wno-all $$(SEC_FLAGS) $$(RT_WERROR) $$(PKG_CPPFLAGS_$(1)) -Ilib -Ipackages/$(1) $$< -o $$@
packages/$(1)/sp_$(1)_$(2)_mt.o: packages/$(1)/sp_$(1)_$(2).c $$(wildcard packages/$(1)/*.h) $$(PKG_NATIVE_HDRS)
	$$(CC) -c $$(COPT) -Wno-all $$(SEC_FLAGS) $$(RT_WERROR) $$(PKG_MT_FLAGS) $$(PKG_CPPFLAGS_$(1)) -Ilib -Ipackages/$(1) $$< -o $$@
packages/$(1)/sp_$(1)_$(2)_pic.o: packages/$(1)/sp_$(1)_$(2).c $$(wildcard packages/$(1)/*.h) $$(PKG_NATIVE_HDRS)
	$$(CC) -c $$(COPT) -Wno-all $$(SEC_FLAGS) $$(RT_WERROR) $$(PIC_DEF) $$(PKG_CPPFLAGS_$(1)) -Ilib -Ipackages/$(1) $$< -o $$@
packages/$(1)/sp_$(1)_$(2)_mt_pic.o: packages/$(1)/sp_$(1)_$(2).c $$(wildcard packages/$(1)/*.h) $$(PKG_NATIVE_HDRS)
	$$(CC) -c $$(COPT) -Wno-all $$(SEC_FLAGS) $$(RT_WERROR) $$(MT_PIC_DEF) $$(PKG_CPPFLAGS_$(1)) -Ilib -Ipackages/$(1) $$< -o $$@
endef
$(eval $(call PKG_PART_RULES,openssl,ssl))

build/sp_cold.o: lib/sp_cold.c | lib/spinel_rt_responds_generated.h
	@mkdir -p build
	$(CC) -c $(COPT) $(SPINEL_DEPFLAGS) -Wno-all $(SEC_FLAGS) $(RT_WERROR) -Ilib -Ilib/regexp -Ilib/regexp/shim lib/sp_cold.c -o build/sp_cold.o

SP_RT_LIB = lib/libspinel_rt.a

# spinel_rt.h precompiled for the flags of spinel's default build (main.c
# pch_command). A build with other flags (--debug among them), or where
# this fails, compiles the header as text.
lib/pch/.written: $(SPINEL) $(SP_RT_LIB) $(RT_HDRS)
	@rm -rf lib/pch
	@$(SPINEL) --write-pch -e '' && touch $@ || rm -rf lib/pch

RT_MEMBERS = sp_bigint sp_crypto sp_pack sp_time sp_core sp_net sp_system sp_gc sp_slab sp_alloc sp_dtoa sp_marshal sp_format sp_format_nf sp_string sp_inspect sp_poly_cold sp_open_eq sp_array sp_str sp_str_cold sp_str_crypt sp_hash sp_proc sp_exc sp_re sp_random sp_fiber sp_sched sp_io sp_iobuffer sp_cold sp_enum_str sp_process sp_process_status sp_rtclass sp_dsend sp_core_methods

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
	@ruby tools/cext-host-api-check.rb
# The extension builder (`spin` with [cext.*] recipes, a gem's extconf.rb run
# through the host CRuby): on demand, not a prerequisite of `make test`. It
# needs a CRuby whose RbConfig flags the builder knows, and the gate stays
# the weight it was. Run it when tools/cext-*.rb, tools/spin.rb or the
# extension runtime changes.
# spin runs bin/spinel-cext-build, beside the compiler, for a [cext.*] recipe
# (tools/spin.rb); building spin does not need it, so the two build side by side.
cext-build-test: bin/spin bin/spinel-cext-build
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

# --no-bigint links lib/sp_bigint_none.o ahead of the archive (src/main.c).
# Its source sits under lib/nobigint/, out of the lib/*.c globs that build
# the whole runtime from source (ext-cruby-test, spin pack), where it would
# collide with sp_bigint.c:
# the bigint entry points the runtime's Bignum branches name, each raising,
# so sp_bigint.o and its arbitrary-precision code stay out of the binary.
SP_BIGINT_NONE_OBJ = lib/sp_bigint_none.o
$(SP_BIGINT_NONE_OBJ): lib/nobigint/sp_bigint_none.c
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(RT_WERROR) $< -o $@

# The markers around spinel's own code and the C from outside the program,
# which src/main.c and RUN_ONE_TEST link in a fixed order (see the comment
# in lib/textmark/sp_fiber_text_end.c).
SP_TEXT_MARK_OBJS = lib/sp_fiber_ext_begin.o lib/sp_fiber_ext_end.o lib/sp_fiber_text_end.o
$(SP_TEXT_MARK_OBJS): lib/%.o: lib/textmark/%.c
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(RT_WERROR) $< -o $@

# Generate compile + archive rules for a runtime archive variant:
# $(1)=archive, $(2)=objdir, $(3)=copt, $(4)=defs, $(5)=extra_members, $(6)=platform_objs
# $(7)=optional shared regexp objects
# Specific regexp pattern rule precedes generic lib rule for GNU Make 3.81 (macOS).
RT_DEP_DIRS := build
define RT_VARIANT_RULES
RT_DEP_DIRS += $(2)
$(2)/regexp/%.o: lib/regexp/%.c $$(RE_HDRS)
	@mkdir -p $$(@D)
	$$(CC) -c $(3) $$(SEC_FLAGS) $$(RE_CASE_FLAGS) $(4) $$(RT_WERROR) -Ilib/regexp -Ilib/regexp/shim $$< -o $$@
$(2)/%.o: lib/%.c | lib/spinel_rt_responds_generated.h
	@mkdir -p $$(@D)
	$$(CC) -c $(3) $$(SPINEL_DEPFLAGS) -Wno-all $$(SEC_FLAGS) $(4) $$(RT_WERROR) -Ilib -Ilib/regexp -Ilib/regexp/shim $$< -o $$@
$(1): $(if $(7),$(7),$$(patsubst lib/regexp/%.c,$(2)/regexp/%.o,$$(RE_SRC))) $$(addprefix $(2)/,$$(addsuffix .o,$$(RT_MEMBERS) $(5))) $(6)
	$$(AR_DET) ar rcs $$@ $$^
endef

# ---- Threaded runtime variant (-DSP_THREADS) ----
# Same sources, compiled with -DSP_THREADS, linked when the program uses
# Thread/Mutex/Queue/... (see codegen's SPINEL_USES_THREADS marker and the
# archive selection in src/main.c). -ftls-model=initial-exec keeps per-worker
# TLS reads a single segment-relative load.
SP_RT_MT_LIB = lib/libspinel_rt_mt.a
MT_DEF = -DSP_THREADS -ftls-model=initial-exec
RE_MT_OBJ = $(patsubst lib/regexp/%.c,build/mt/regexp/%.o,$(RE_SRC))
$(eval $(call RT_VARIANT_RULES,$(SP_RT_MT_LIB),build/mt,$$(COPT),$$(MT_DEF),,$$(PLATFORM_MT_OBJ)))

# ---- Runtime variants for --gc=none (-DSP_GC_NONE) ----
# lib/sp_gc_none.c, in these archives only, defines the markers as nothing for
# an object built with the collector that links them (a package's native object) (#10699).
NOGC_DEF = -DSP_GC_NONE
NOGC_EXTRA_FLAGS := $(filter-out -DSP_GC_NONE,$(NOGC_DEF))
SP_RT_NOGC_LIB = lib/libspinel_rt_nogc.a
SP_RT_MT_NOGC_LIB = lib/libspinel_rt_mt_nogc.a
$(eval $(call RT_VARIANT_RULES,$(SP_RT_NOGC_LIB),build/nogc,$$(COPT),$$(NOGC_DEF),sp_gc_none,$$(PLATFORM_OBJ),$(if $(NOGC_EXTRA_FLAGS),,$$(RE_OBJ))))
$(eval $(call RT_VARIANT_RULES,$(SP_RT_MT_NOGC_LIB),build/mt-nogc,$$(COPT),$$(MT_DEF) $$(NOGC_DEF),sp_gc_none,$$(PLATFORM_MT_OBJ),$(if $(NOGC_EXTRA_FLAGS),,$$(RE_MT_OBJ))))

# ---- --exceptions=abort runtime (-DSP_EXC_ABORT) ----
# A host program built with --exceptions=abort: no setjmp/longjmp, a raise
# prints `Class: message` and traps (lib/sp_exc.c). The report form
# (-DSP_EXC_ABORT_REPORT), linked for a --debug or -g build, gives the full
# uncaught report (backtrace, the exception's #message, at_exit) first.
SP_RT_NOEXC_LIB = lib/libspinel_rt_noexc.a
SP_RT_NOEXC_REPORT_LIB = lib/libspinel_rt_noexc_report.a
build/noexc/%.o: lib/%.c $(RT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(RT_WERROR) -DSP_EXC_ABORT -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@
build/noexc-report/%.o: lib/%.c $(RT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(RT_WERROR) -DSP_EXC_ABORT -DSP_EXC_ABORT_REPORT -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@
$(SP_RT_NOEXC_LIB): $(RE_OBJ) $(addprefix build/noexc/,$(addsuffix .o,$(RT_MEMBERS))) $(PLATFORM_OBJ)
	$(AR_DET) ar rcs $@ $^
$(SP_RT_NOEXC_REPORT_LIB): $(RE_OBJ) $(addprefix build/noexc-report/,$(addsuffix .o,$(RT_MEMBERS))) $(PLATFORM_OBJ)
	$(AR_DET) ar rcs $@ $^
# Not part of `all`: two more compiles of every runtime unit, which only a
# host --exceptions=abort build links. `install` ships them,
# exceptions-abort-test builds them, and spinel names this target when one
# is missing.
.PHONY: noexc-runtimes
noexc-runtimes: $(SP_RT_NOEXC_LIB) $(SP_RT_NOEXC_REPORT_LIB)
# ...but once built, `all` keeps them current: an archive that exists is a
# prerequisite of `all`, so a runtime change rebuilds it rather than leaving
# a stale one for --exceptions=abort to link.
all: $(wildcard $(SP_RT_NOEXC_LIB) $(SP_RT_NOEXC_REPORT_LIB))

# ---- Position-independent runtime (-fPIC) ----
# The same sources, compiled -fPIC, for a library (--ext-init/--ext-entry)
# a host loads as a shared object (`make runtime-pic`).
SP_RT_PIC_LIB = lib/libspinel_rt_pic.a
PIC_DEF = -fPIC
$(eval $(call RT_VARIANT_RULES,$(SP_RT_PIC_LIB),build/pic,$$(COPT),$$(PIC_DEF),,$$(PLATFORM_OBJ)))

.PHONY: runtime-pic
runtime-pic: $(SP_RT_PIC_LIB)

# The threaded PIC runtime (-DSP_THREADS -fPIC, without -ftls-model=initial-exec,
# since dlopen'd modules get only a small static TLS surplus). MT_PIC_TLS passes
# a TLS dialect override if desired.
SP_RT_MT_PIC_LIB = lib/libspinel_rt_mt_pic.a
MT_PIC_TLS ?=
MT_PIC_DEF = -DSP_THREADS -fPIC $(MT_PIC_TLS)
$(eval $(call RT_VARIANT_RULES,$(SP_RT_MT_PIC_LIB),build/mt-pic,$$(COPT),$$(MT_PIC_DEF),,$$(PLATFORM_MT_OBJ)))

runtime-pic: $(SP_RT_MT_PIC_LIB)

# The bundled packages' objects the same two ways: a library that requires
# one names packages/<p>/sp_<p>.o in its C (SPINEL_LINK_OBJ), and a shared
# object links packages/<p>/sp_<p>_pic.o in its place, or sp_<p>_mt_pic.o
# when it uses threads. Each is compiled as the package's own rule compiles
# it (above), sharing PKG_NATIVE_HDRS and PKG_CPPFLAGS_<p>.
define PKG_PIC_RULES
packages/$(1)/sp_$(1)_pic.o: packages/$(1)/sp_$(1).c $$(wildcard packages/$(1)/*.h) $$(PKG_NATIVE_HDRS)
	$$(CC) -c $$(COPT) -Wno-all $$(SEC_FLAGS) $$(RT_WERROR) $$(PIC_DEF) $$(PKG_CPPFLAGS_$(1)) -Ilib -Ipackages/$(1) $$< -o $$@
packages/$(1)/sp_$(1)_mt_pic.o: packages/$(1)/sp_$(1).c $$(wildcard packages/$(1)/*.h) $$(PKG_NATIVE_HDRS)
	$$(CC) -c $$(COPT) -Wno-all $$(SEC_FLAGS) $$(RT_WERROR) $$(MT_PIC_DEF) $$(PKG_CPPFLAGS_$(1)) -Ilib -Ipackages/$(1) $$< -o $$@
endef
$(foreach p,$(sort $(patsubst packages/%/,%,$(dir $(BUNDLED_NATIVE_OBJS)))),$(eval $(call PKG_PIC_RULES,$(p))))
BUNDLED_NATIVE_PIC_OBJS = $(BUNDLED_NATIVE_OBJS:.o=_pic.o)
BUNDLED_NATIVE_MT_PIC_OBJS = $(BUNDLED_NATIVE_OBJS:.o=_mt_pic.o)

runtime-pic: $(BUNDLED_NATIVE_PIC_OBJS) $(BUNDLED_NATIVE_MT_PIC_OBJS)

# ---- ThreadSanitizer build of the threaded runtime (Phase 1 validation) ----
# Not built by default (TSan slows the build and binary); `make tsan-archive` on demand.
SP_RT_MT_TSAN_LIB = lib/libspinel_rt_mt_tsan.a
TSAN_DEF = $(MT_DEF) -fsanitize=thread -g
RE_MT_TSAN_OBJ = $(patsubst lib/regexp/%.c,build/mt-tsan/regexp/%.o,$(RE_SRC))
$(eval $(call RT_VARIANT_RULES,$(SP_RT_MT_TSAN_LIB),build/mt-tsan,-O1,$$(TSAN_DEF),, ))

RT_DEP_OBJS := $(foreach dir,$(RT_DEP_DIRS),$(patsubst lib/%.c,$(dir)/%.o,$(wildcard lib/*.c)))
RT_DEPS := $(wildcard $(RT_DEP_OBJS:.o=.d))
$(filter-out $(RT_DEPS:.d=.o),$(RT_DEP_OBJS)): FORCE
-include $(RT_DEPS)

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

# The .rb files directly in the directories $(1), listed with no glob on a
# command line: the corpus's names outgrew ARG_MAX on the BSDs, and
# OpenBSD's sh has no printf builtin to list them. /dev/null keeps a grep
# that xargs runs on no file from reading its stdin.
rb_files = find $(1) -maxdepth 1 -name '*.rb' -type f | sort
rb_grep = $(shell $(call rb_files,$(2)) | xargs grep $(1) /dev/null)
include mk/wasm.mk
include mk/newlib.mk
include mk/emscripten.mk

regexp: $(SP_RT_LIB) $(SP_BIGINT_NONE_OBJ) $(SP_TEXT_MARK_OBJS) $(SP_RT_MT_LIB) $(SP_RT_NOGC_LIB) $(SP_RT_MT_NOGC_LIB)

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
# The tools are development builds (--incremental, docs/profiling.md): the
# objects of their units are cached in build/tool-cache, so a change to the
# compiler that leaves a tool's C mostly as it was compiles the units it
# changed, not the whole tool again. Their code goes without inlining across
# units (docs/limitations.md); what they spend their time on is running
# spinel and cc. The units are 1M, not the default 256K: a build with an
# empty cache (a fresh tree, every CI run) compiles all of them, and at 256K
# spinel-cext-build's eleven took 3.5 times the CPU of one plain compile; its
# four at 1M take about 1.5 times, in less wall time than one.
TOOL_SPINEL = SPINEL_CACHE_DIR=build/tool-cache $(SPINEL) --incremental --unit-bytes=1M

tools: $(TOOL_BINS) bin/spin

# ---- The interpreter ----

# Fluxpinel (fluxpinel/) is the interpreter: `spinel run` and `spinel irb`
# start bin/fluxpinel (src/main.c, exec_interpreter). This target builds
# it, with the Ruby libraries of IRB, and links it beside the compiler. No
# other target builds it. The build needs a ruby and libffi, and the
# libraries come from rubygems.org the first time (fluxpinel/README.md,
# Build from a checkout). SPINEL is Fluxpinel's name for this checkout and
# this Makefile's for bin/spinel; with a SPINEL in the environment, make
# passed it on with this Makefile's value, so it is given here.
.PHONY: fluxpinel
fluxpinel: all
	+$(MAKE) -C fluxpinel libs SPINEL=$(CURDIR)
	+$(MAKE) -C fluxpinel all SPINEL=$(CURDIR)
	ln -sf ../fluxpinel/build/fluxpinel bin/fluxpinel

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
	$(TOOL_SPINEL) -I build tools/spin.rb -o bin/spin
	@if [ -n "$(RBS_EXTRACT_TARGET)" ]; then \
	  cp -f $(RBS_EXTRACT_BIN) bin/spinel_rbs_extract; \
	  echo "$(RBS_EXTRACT_BIN) -> bin/spinel_rbs_extract"; \
	fi

bin/spinel-%: tools/%.rb tools/tool_common.rb $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB) $(TOOL_LINK_OBJS)
	@mkdir -p bin
	$(TOOL_SPINEL) $< -o $@
bin/spinel-bisect: tools/bisect_search.rb

# The builds, gate driver and OpenSSL prefix probes need no corpus scan.
# gate-legs and any mixed invocation with a test goal still load all tests.
ifneq ($(filter-out all deps regexp $(SPINEL) $(SPINEL_TIMEOUT) gate gate-full openssl-prefix-show \
    $(SP_RT_LIB) $(SP_RT_MT_LIB) $(SP_RT_NOGC_LIB) $(SP_RT_MT_NOGC_LIB) \
    $(SPINEL_DEP_OBJS) build/csrc/re_lit_check.o,$(MAKECMDGOALS)),)
include mk/test.mk
endif
include mk/integration.mk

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
	  SPINEL_INT_BITS="$(SPINEL_INT_BITS)" FFI_AVAILABLE="$(FFI_AVAILABLE)" \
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
	$(SPINEL) "$$src" --emit-rbs -o "$$tmp/g.rbs" >"$$tmp/g3.err" 2>&1; rc=$$?; \
	[ $$rc -eq 1 ] || { echo "collect-errors-test: FAIL (--emit-rbs on a refused program exited $$rc, not 1)"; ok=0; }; \
	[ ! -f "$$tmp/g.rbs" ] || { echo "collect-errors-test: FAIL (--emit-rbs wrote a refused program's RBS)"; ok=0; }; \
	grep -q 'unsupported class variable read' "$$tmp/g3.err" || { echo "collect-errors-test: FAIL (--emit-rbs did not report the refusal)"; ok=0; }; \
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

# A parse error as CRuby with Prism prints it: the source lines, the `^~~`
# underline, a repeated message once, color only on a terminal
# (tools/parse_errors_check.sh).
.PHONY: parse-errors-test
test-run: parse-errors-test
parse-errors-test: $(SPINEL)
	@tools/parse_errors_check.sh

# The scope each local variable node, parameter and block-local is declared in
# (its `decl`, from Prism's scope nesting): test/decl/NAME.decl, written by
# tools/decl_check.sh --write. make test runs it.
.PHONY: decl-test
decl-test: $(SPINEL)
	@SPINEL=$(SPINEL) tools/decl_check.sh

# SIGINT with no trap: an Interrupt in the main thread (test/signal_default_interrupt.rb),
# and when nothing rescues it the ensure runs and the process ends by SIGINT, a parent reads 130 (#7202).
signal-default-test: $(SPINEL) $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@tmp=$$(mktemp -d "$${TMPDIR:-/tmp}/spinel-sigdef.XXXXXX"); ok=1; \
	$(SPINEL) test/signal/interrupt_unrescued.rb -o "$$tmp/iu" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  "$$tmp/iu" > "$$tmp/out" 2>/dev/null; rc=$$?; \
	  [ "$$rc" -eq 130 ] || { echo "signal-default-test: FAIL (exit $$rc, want 130: ended by SIGINT)"; ok=0; }; \
	  [ "$$(cat "$$tmp/out")" = "ensure ran" ] || { echo "signal-default-test: FAIL (the ensure did not run, or the program went on)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/interrupt_tight_loop.rb -o "$$tmp/tl" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile tight loop)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  [ "$$($(TIMEOUT10) "$$tmp/tl" 2>/dev/null)" = "loop interrupted" ] || { echo "signal-default-test: FAIL (a SIGINT did not reach a loop with no call: #9222's poll)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/interrupt_pure_iterator.rb -o "$$tmp/pi" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile pure iterator)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  [ "$$($(TIMEOUT10) "$$tmp/pi" 2>/dev/null | tr '\n' ' ')" = "each interrupted times interrupted " ] || { echo "signal-default-test: FAIL (a SIGINT did not reach a counting iterator with a pure block)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/interrupt_chunked_store.rb -o "$$tmp/cs" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile chunked store)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  [ "$$($(TIMEOUT10) "$$tmp/cs" 2>/dev/null | tr '\n' ' ')" = "ivar advanced struct advanced attr advanced cell advanced ivar pair in step " ] || { echo "signal-default-test: FAIL (a rescue of a SIGINT in a scalar loop read a store from before the loop: chunked loop)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/interrupt_rescue_locals.rb -o "$$tmp/rl" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile rescue locals)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  [ "$$($(TIMEOUT10) "$$tmp/rl" 2>/dev/null | tr '\n' ' ')" = "while in step def rescue in step ensure in step rescue => e passed it on nested while in step nested times in step else in step " ] || { echo "signal-default-test: FAIL (a rescue of a SIGINT in a scalar loop saw a pass half done: poll_rescue_frame)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/trap_pure_loop.rb -o "$$tmp/tp" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile trap pure loop)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  $(TIMEOUT10) "$$tmp/tp" > "$$tmp/tp.out" 2>/dev/null; rc=$$?; \
	  [ "$$rc" -eq 0 ] && [ "$$(tr '\n' ' ' < "$$tmp/tp.out")" = "while stopped method stopped times stopped recursion stopped nest stopped " ] || { echo "signal-default-test: FAIL (a trap's proc did not run in a loop that computes only on scalars: it runs at a poll; exit $$rc)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/interrupt_recursion.rb -o "$$tmp/ir" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile recursion)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  [ "$$($(TIMEOUT10) "$$tmp/ir" 2>/dev/null)" = "recursion interrupted" ] || { echo "signal-default-test: FAIL (a SIGINT did not reach a recursion with no loop: the call graph lost its cycle, #9377)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/interrupt_initialize_recursion.rb -o "$$tmp/iir" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile initialize recursion)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  [ "$$($(TIMEOUT10) "$$tmp/iir" 2>/dev/null)" = "recursion interrupted" ] || { echo "signal-default-test: FAIL (a SIGINT did not reach a recursion through new: the call graph lost the edge from new to initialize)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/interrupt_class_value_new.rb -o "$$tmp/icv" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile class value new)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  [ "$$($(TIMEOUT10) "$$tmp/icv" 2>/dev/null)" = "recursion interrupted" ] || { echo "signal-default-test: FAIL (a SIGINT did not reach a recursion through new on a class value: the call graph lost the edge to every initialize)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/interrupt_super_new_recursion.rb -o "$$tmp/isn" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile super new recursion)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  [ "$$($(TIMEOUT10) "$$tmp/isn" 2>/dev/null)" = "recursion interrupted" ] || { echo "signal-default-test: FAIL (a SIGINT did not reach a recursion through a program new's super)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/interrupt_mixed_new_recursion.rb -o "$$tmp/imn" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile mixed new recursion)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  [ "$$($(TIMEOUT10) "$$tmp/imn" 2>/dev/null)" = "recursion interrupted" ] || { echo "signal-default-test: FAIL (a SIGINT did not reach a recursion through new on a class value that may take the builtin new: the call graph lost the edge to its initialize)"; ok=0; }; \
	fi; \
	$(SPINEL) test/signal/interrupt_dynamic_call.rb -o "$$tmp/idc" >/dev/null 2>&1 || { echo "signal-default-test: FAIL (compile dynamic call)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  [ "$$($(TIMEOUT10) "$$tmp/idc" 2>/dev/null)" = "dynamic call interrupted" ] || { echo "signal-default-test: FAIL (a SIGINT did not reach a recursion through a proc's call made in a spliced yielder)"; ok=0; }; \
	fi; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "signal-default-test: pass"; else exit 1; fi

# #9222, on demand (a run whose outcome is down to where a signal lands is not
# a gate's): the reporter's allocating loop, 20 times, has to answer as CRuby
# every time; a SIGINT reaches a program blocked in gets on a pipe.
signal-safe-test: $(SPINEL) $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@tmp=$$(mktemp -d "$${TMPDIR:-/tmp}/spinel-sigsafe.XXXXXX"); ok=1; \
	$(SPINEL) test/signal/interrupt_allocating.rb -o "$$tmp/ia" >/dev/null 2>&1 || { echo "signal-safe-test: FAIL (compile)"; ok=0; }; \
	if [ $$ok -eq 1 ]; then for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do \
	  [ "$$($(SPINEL_TIMEOUT) 20 "$$tmp/ia" 2>&1 | tr '\n' ' ')" = "rescued 5001 ensure 4892 " ] || { echo "signal-safe-test: FAIL (run $$i)"; ok=0; break; }; \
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
	+@$(MAKE) --no-print-directory alloc-report-test infer-test collect-errors-test spin-check diff-test run-test traits-check-test ty-setter-check node-fields-check imemo-shadow-test bop-arity-check-test bop-features-check-test bop-callbacks-test bop-share-check-test poly-cold-test share-strings-test wrap-test process-clock-test process-fork-fail-test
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
	@bin=$$(mktemp /tmp/spinel-thexit.XXXXXX); ok=1; \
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
# after them, a node's type in route_object_ivar.rb. In the last two a yield
# was asked for while another method's sites were being joined, and answered
# under that question.
IMEMO_SHADOW_PROGRAMS = test/proc_curry_arity_arg.rb test/issue_3071.rb \
  test/string_receiver_snapshot_copy.rb test/issue_3069.rb test/to_set_forms.rb \
  test/enumerator_produce_pair.rb test/issue_3174.rb test/set_comparator_block.rb \
  test/builtin_singleton_alias_user.rb test/kw_only_positional_hash_sym_local.rb \
  test/route_object_ivar.rb test/new_block_yields_versioned_initialize.rb \
  test/yield_in_replaced_method_reopened_callee.rb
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
# Monotonic ceilings for #7100 Layer 1 and #11391 architectural KPIs
# (tools/arch_kpi.baseline). Fails if any bypass or legacy metric grows.
arch-kpi-check:
	@ruby tools/arch_kpi_check.rb

arch-kpi-report:
	@ruby tools/arch_kpi_check.rb --report

# A typed container's store and search entry names come from its row (typed_elem_store_sfx): no src/ line
# formats one by hand or spells a deleted bytes entry, unless tools/entry_names.allow says why it cannot
# name one for a String kind.
entry-names-check:
	@ruby tools/entry_names_check.rb

node-fields-check:
	@ruby tools/node_fields_check.rb

ty-setter-check: $(SPINEL)
	@printf '%s\n' $(patsubst build/csrc/%.o,src/%.c,$(SPINEL_OBJ)) | \
	 xargs -P $(NPROC) -I{} $(CC) $(CFLAGS) -fsyntax-only -DSP_TY_GUARD $(TY_GUARD_QUAL) -Isrc -Ibuild/csrc -I$(PRISM_INC) {} && \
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
build/csrc/builtin_ops-share-check.o: src/builtin_ops.c tools/builtin_share_spec.inc $(SPINEL_HDRS) | build/csrc
	$(CC) $(CFLAGS) -DSP_BOP_SHARE_CHECK -Isrc -Ibuild/csrc -Itools -c $< -o $@

build/csrc/main-share-check.o: src/main.c build/csrc/spinel_rev.h $(SPINEL_HDRS) | build/csrc
	$(CC) $(CFLAGS) -DSP_BOP_SHARE_CHECK -Isrc -Ibuild/csrc -c $< -o $@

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
	@tmp=$$(mktemp -d /tmp/spinel-value-pos.XXXXXX); \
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

# Pre-generated boot/add-on entry names and builtin container method names
# (src/boot_tables.inc) so compiling a program does not speculatively parse
# builtins/*.rb and boot packages. Fails when stale until `make boot-tables-regen`.
boot-tables-check:
	@if ! command -v $(VALUE_EDGES_RUBY) >/dev/null 2>&1; then \
	  echo "boot-tables-check: skipped (no $(VALUE_EDGES_RUBY))"; \
	else \
	  $(VALUE_EDGES_RUBY) tools/gen_boot_tables.rb --check; \
	fi
boot-tables-regen:
	@$(VALUE_EDGES_RUBY) tools/gen_boot_tables.rb --write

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
# since. The limit sits about 5% above. Since --emit-rbs runs the emission
# too (#15070: a program the compile refuses writes no RBS), the count holds
# the C emission's: each link diagnosed the receiver chain below it
# (diagnose_unsupported_call), 7.50x, until a chain walked clean was kept
# (cplan_limits_cleared); 4.17x since.
STR_CHAIN_LIMIT ?= 4.6
# Engine checks a desugar folds by id (test/scale/engine_folds.sh), at 4,000
# and 8,000 checks, each fold retyping nodes in place. The kind index counts
# the ids it copies and merges: moving a retyped node's id by shifting its
# kind's ids, once per node, read 2.50x here; one merge per kind at the next
# ask reads 2.00x.
ENGINE_FOLDS_LIMIT ?= 2.2
# A chain of N methods, each answering one of three calls of the one below,
# and one store into a row of the table read through the top of the chain
# (test/scale/answer_call_chain.sh), compiled to C at N=6 and N=12. The walk
# from the store to the table's literals (container_literals) follows the
# values each method answers; following a call again by every path to it
# tripled the walk per link, 160x here (and a compile of more than a minute
# at N=16). With each call followed once per walk (container_call_seen) the
# ratio is 1.80x.
ANSWER_CALL_CHAIN_LIMIT ?= 2.0
# A class with an each and a map of its own, and a chain of 2N calls with a
# block of those names on an Array (test/scale/block_call_chain.sh), compiled
# to C at N=10 and N=20. Whether a call's block becomes a proc for an override
# further down (a_call_lifts_block) reads the type of the chain below the
# call. Read with no memo, each link read the links below it several times
# over, exponential in the chain's length: N=4 took 2480 times the work of
# N=2, and N=5 more than a minute, so N=20 is compiled under a CPU-time limit
# first. With the answers kept (g_prmemo) the ratio is 2.70x.
BLOCK_CALL_CHAIN_LIMIT ?= 3.1
# A chain of N methods, each answering one of eight calls of the one below,
# down to an object-Array ivar, with a nil push through the top of the chain
# (test/scale/nil_elem_mark_chain.sh), compiled to C at N=4 and N=8. Without
# value-origin deduplication in nf_elem_mark_back, revisiting each call per
# path explodes by 8^N across the depth cap; with vo_walk_run the ratio stays
# linear.
NIL_ELEM_MARK_LIMIT ?= 2.2
# A chain of N methods, each answering one of ten calls of the one below, down
# to `false`, feeding the left operand of `||` under an inline RBS return
# signature (test/scale/seed_value_chain.sh), compiled to C at N=3 and N=6.
# Without VoMemo deduplication in seed_value_only, revisiting each callee per
# path explodes by 10^N across the depth cap; with VoMemo the ratio stays linear.
SEED_VALUE_CHAIN_LIMIT ?= 2.2
# A method whose case expression has N nil arms and one Array arm, assigned
# into a local N times before an element widening store
# (test/scale/method_leaves_alias.sh), compiled to C at N=200 and N=400.
# Without caching per-scope return leaves (comp_method_leaves), every call
# site re-walks the N-arm body and reads 2.97x here; with the cache it reads
# 1.97x. Later passes (an_method_backstops at 2.94x, an_post_fixpoint at
# 3.30x) brought master to 2.29x; cutting an_cls_facts work by ~77-80%
# (619k->143k at N=200, 1.19M->241k at N=400; 1.92x->1.69x) reduces total
# work at both sizes (5.36M->4.88M, 12.27M->11.32M) and nudges the ratio to
# 2.32x.
METHOD_LEAVES_LIMIT ?= 2.4
# K methods on Object, each called from its own reopening of Array
# (test/scale/object_overrides.sh), compiled to C at K=200 and K=400. With a
# walk of the program per Object def and reopening the ratio reads 7.6x; with
# the reopenings indexed once it reads 2.4x.
OBJECT_OVERRIDES_LIMIT ?= 3.0
# A chain of N local reassignments, each selecting the previous local across
# six case arms, down to two lambda literals passed as &p
# (test/scale/proc_reach_dag.sh), compiled to C at N=4 and N=8. Without
# value-origin deduplication in proc_literals_reaching, the work ratio explodes
# past 160x; with vo_walk_run it stays linear.
PROC_REACH_DAG_LIMIT ?= 2.2
# A chain of N methods, each answering one of sixteen calls of the one below,
# down to a boxed Array[Integer] / Integer union under an inline Array[Integer]
# return signature (test/scale/arr_box_seed_dag.sh), compiled to C at N=2 and
# N=4. Without VoWalk memoization in arr_box_other_form, revisiting each callee
# per path explodes by 16^N across the depth cap; with vo_walk_run the ratio
# stays linear.
ARR_BOX_SEED_DAG_LIMIT ?= 2.2
# A chain of N methods, each answering one of sixteen calls of the one below,
# down to a non-nil Integer Array literal (test/scale/nullable_elem_dag.sh),
# compiled to C at N=2 and N=4. Without VoWalk memoization in
# nullable_int_elem_expr, revisiting each callee per path explodes by 16^N
# across the depth cap; with vo_walk_run the ratio stays linear.
NULLABLE_ELEM_DAG_LIMIT ?= 2.3
# A chain of N methods, each answering one of sixteen calls of the one below,
# down to an Integer Array literal pushed with a String
# (test/scale/src_walk_dag.sh), compiled to C at N=2 and N=4. Without VoMemo
# deduplication in SrcWalk, array_src_walk revisits each callee 16^N times in
# check and apply passes; with VoMemo the ratio stays linear.
SRC_WALK_DAG_LIMIT ?= 2.2
# N copies of a chain of container reads ending in a send of the last
# (test/scale/send_container_chain.sh), compiled at N=12 and N=24. The search
# for a computed name (container_read_holds_computed_at) met each container
# again by every write of the local that reads it: 13 s at 20 copies, 192 s at
# 30. With each container searched once per query (g_crh_seen) the work is
# linear in the copies.
SEND_CONTAINER_CHAIN_LIMIT ?= 2.6
# N distinct chains of container reads and N sends through copies of one chain
# (test/scale/send_container_fanout.sh), compiled at N=50 and N=100. Each send
# searched every container and each search walked every write, so the compile
# grew as the cube of N (26 s at 100); the answer for a container is kept for
# the pass.
SEND_CONTAINER_FANOUT_LIMIT ?= 3.0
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
# Computed sends nested in each other's arguments (test/scale/nested_sends.sh),
# at 2 and 4 deep: with the argument under each arm of the send, the walks
# met the innermost one once for each way to it, 585x.
NESTED_SENDS_LIMIT ?= 1.6
# Open method histories (test/scale/cond_defs.sh), compiled to C at K=200 and
# K=400: K define_methods under a run-time condition and K defs in one
# iterator's block of one class, and K classes with one of each. Each history
# gets its entry and each version's statement its cell's write; the writes of
# one statement list are placed in one rebuild of it, where one copy of the
# list per write grew as K^2.
COND_DEFS_LIMIT ?= 2.2
# N methods made twice and called after each version, in a class with a
# definer nothing calls (test/scale/uncalled_definer.sh), at N=200 and N=400.
UNCALLED_DEFINER_LIMIT ?= 2.3
# `...` forwarders of one name (test/scale/dot_forwarders.sh) in 200 and 400
# classes: each walked the program for the def around each sibling's call,
# 7.4x.
DOT_FORWARDERS_LIMIT ?= 2.3
# The same program at K=800 and K=3200, by the whole compile's work: a
# parent map of the whole program rebuilt per history (nt_parents counts
# its walk) read 13.5x by CPU time, where the program reads 5.8x to 6.7x
# (the rest of the compiler grows faster than linearly in the K classes).
# It was timed until the count saw the walk; a time ratio moved with the
# machine's cores and load (#12183).
COND_DEFS_CPU_LIMIT ?= 6.5
# N classes each unrolling a loop over its own constant list
# (test/scale/table_loop_consts.sh), compiled at N=200 and N=400.
TABLE_LOOP_CONSTS_LIMIT ?= 2.8
# N classes each with a method of one name that asks block_given? and is
# reached by super (test/scale/yield_super_calls.sh), at N=200 and N=400.
YIELD_SUPER_CALLS_LIMIT ?= 2.6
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
# 4x the classes, linear with the incremental (name, class) hash index
# (smx). smx_scan counts each entry it reads; the line was timed until
# work counting covered those lookups, and a time ratio moved with the
# machine's cores and load (#12183).
INHERITED_CLASS_CALLS_LIMIT ?= 4.4
# N `x = begin; k; rescue => e; 0; end` in one scope, every arm binding the
# same name (test/scale/rescue_shared_name.sh), at N=200 and N=800, by the
# class structure phase's work: type_rescue_bindings asked at every arm
# whether an ordinary write reaches the name, over every binding of it and
# each against every arm, and walked every begin to find a bare arm's own
# (cubic: 800 arms took seconds, 1600 twenty): 61.43x at 4x the arms, and
# 4.00x with the answer asked once per name and the begins read once.
RESCUE_SHARED_NAME_LIMIT ?= 4.4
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
# N classes with method_missing against N plain ones (test/scale/mm_conversions.sh),
# compiled to C at N=20 and N=40: the work of the 20 more classes with method_missing
# over that of the 20 more plain ones. Each such class takes a helper for each
# conversion (desugar_conv_method_missing), whose call of method_missing widens its
# __send__ to each conversion's name: 0.62x without the helpers, 8.77x with them
# called (not spliced, which read more), 9.83x with the to_ary of desugar_missing_to_ary
# beside them, 8.71x once dsend_mm_param_names passes a send of a method_missing's own
# name without asking the callers. Linear in N either way, so no ratio at 2x N sees them.
# (At N=10 the classes without helpers read more than at N=20.)
MM_CONVERSIONS_LIMIT ?= 10
# Splices into one class (test/scale/splices.sh), compiled to C at K=200 and
# K=400: an included hook whose class_eval block runs K class_eval texts in
# its includer, and K texts in the class's own body, K over a constant list
# and K over a literal list. The graft asked, per constant-list site, whether
# a read of the constant changes it by scanning every constant and call of
# the program, and read 2.09x; asked of an index kept for the step
# (SceConsts), 2.03x. A whole-program rebuild per splice reads as K^2 here.
SPLICES_LIMIT ?= 2.2
# K modules that extend one Concern, each with a def in its included block, a
# class for each and one that includes them all (test/scale/concern_hooks.sh),
# compiled to C at K=100 and K=200. Each hook's edits rebuilt the call-name
# index, and each spliced send was resolved before its name was read: 3.09x,
# and 2.42x with the index mended and the name read first.
CONCERN_HOOKS_LIMIT ?= 2.7
# Classes that each write and read one instance variable name, on the class
# and on an instance (test/scale/class_ivars.sh), at N=100 and N=200: 2.02x,
# and 2.43x when a reader's variable was followed by its bare name over each
# class's writes and a call on a named class was bound to each class.
CLASS_IVARS_LIMIT ?= 2.2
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
# N classes whose method keeps a block and N macro calls that leave a call
# as written (test/scale/class_macro_left_calls.sh), compiled at N = 100 and
# 200: what the code such a call may run touches is asked of a table made
# once for the program (ct_macro_touches), 2.00x; walked again after each
# expansion, 2.65x (3.00x at the next doubling).
CLASS_MACRO_LEFT_CALLS_LIMIT ?= 2.2
# One class of K instance variable writes and K macro calls in turn
# (test/scale/class_macro_ivars.sh), under graph at K = 200 and 400: a
# call's copy of the state that searched itself for each name read 5.7x.
CLASS_MACRO_IVARS_LIMIT ?= 2.3
# N classes that each write and read a constant SIZE and nest a class In
# (test/scale/const_collisions.sh), at N = 400 and 800: the work of the
# constant steps alone (prepare_class_headers, elab_prov_apply,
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
# N methods that each read a constant an inner module writes under a condition
# (test/scale/const_fall_out.sh), compiled to C at N=200 and N=400. Each read
# rewritten before the next was asked rebuilt the load record per read; all
# asked first, the whole compile's work is 2.00x (desugar_const_fall_out).
CONST_FALL_OUT_LIMIT ?= 2.25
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
# Subsequent passes (notably an_class_structure at 3.54x) brought master to
# 2.39x; cutting linear fixpoint work (-15M/-30M, 2.00x) nudges the ratio
# to 2.404x even as total work drops at both sizes. Skipping settled call
# sites in an_cls_facts (42.6M to 15.8M and 98.3M to 39.9M) takes 7 to 8%
# off both sizes of the `read` pair and moves it from 2.444x to 2.466x: what
# is left of its growth is an_class_structure's, where register_extends asks
# the load record about every history of a name for each copy (lr_span_live).
MODULE_FUNCTIONS_LIMIT ?= 2.5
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
# test/scale/dispatch_table_local.sh: a local stored at each of N table sites
# costs over the same stores without it 1.11x at N=1000 and 1.23x at 2000
# (growth 1.10, as master); walking the local's writes per store grew it 1.85.
DISPATCH_TABLE_LOCAL_LIMIT ?= 1.4
# N writes of one local, each the value of a call of another of the
# program's N methods (test/scale/own_method_writes.sh), compiled to C at
# N=400 and N=800: whether a called name is one def alone defines walked the
# whole program per write, 2.76x; 2.03x with the names other forms define
# read once (nb_other_names_fill).
OWN_METHOD_WRITES_LIMIT ?= 2.2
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
# asks in the frame (#12542). 2.46x where each lookup along String's chain
# asked every entry and each constant search walked every mixin; 2.25x
# with the lookups reading the per-name index of the histories. The limit
# sits just above.
MISSING_METHOD_SITES_LIMIT ?= 2.35
# N call sites asking String's chain, N/2 reopenings long, for a name only
# String's method_missing answers, the modules holding other names
# (test/scale/long_chain_asks.sh), compiled to C at N=400 and N=800:
# desugar_missing_method_calls's counted work. 2.16x where the lookups
# asked every chain entry and mixin, 2.05x with the per-name index.
LONG_CHAIN_ASKS_LIMIT ?= 2.1
# ...and the desugaring and registration steps' counted work on the same
# programs (an_desugar_register), N/2 reopenings of String each including a
# module: 3.56x where passes over a builtin's reopenings walked the table
# or every reopening once per reopening, 2.17x with each found once.
DESUGAR_REGISTER_REOPENS_LIMIT ?= 2.27
# N classes with a method_missing that falls back to super, which makes the
# run-time method_defined? table (test/scale/refl_method_table.sh), compiled
# to C at N=200 and N=400: the table's own counted work
# (cg_refl_method_defined). 3.74x at 2x the classes where every class was
# asked for every name of every class; 2.40x where a class is asked only
# for the names its chain may answer (#14182). The limit sits between them.
REFL_METHOD_TABLE_LIMIT ?= 3.0
# N classes without constants, each asked by const_get and const_defined?
# with a computed name (test/scale/const_get_classes.sh), compiled to C at
# N=100: the whole compile's counted work over that of the same calls on one
# class. 7.73x where each class's calls had arms of their own, 1.00x where
# the classes share one set.
CONST_GET_CLASSES_LIMIT ?= 1.3
# K layers of two class methods calling both of the next layer bare, the
# last calling the first (test/scale/cmethod_cycles.sh), compiled to C at
# K=20 and K=40: the whole compile's counted work, 1.98x where each group
# of such calls is decided once (cm_self_cls_visit); a walk that worked a
# method out again on each path into it grew as 2^K. Each compile runs
# under a CPU-time limit, as the fan-out cases do, so such a walk fails the
# case instead of running on.
CMETHOD_CYCLES_LIMIT ?= 2.20
# N classes whose each hands its block on to the each of what a method of
# theirs answers, before that has a type, and a program `[]=` as the last
# statement of a block of one of them (test/scale/block_forward_cycles.sh),
# compiled to C at N=20 and N=40: the whole compile's counted work. Whether
# the iterator throws the block's values away asks every each of the
# program from each; a method whose answer rested on one still being asked
# was searched again on each path into it, which grew as N! (a minute at
# N=12); 2.18x with such a method held for the rest of the ask
# (cplan_block_value_ignored). Each compile runs under a CPU-time limit.
BLOCK_FORWARD_CYCLES_LIMIT ?= 2.6
# N calls that each hand a local proc on as `&blk`
# (test/scale/local_proc_forwards.sh), compiled to C at N=800 and N=1600: the
# whole compile's counted work. Asked after each rewrite, the local's closure
# writes and nils indexed the program again (see fwa_fill).
LOCAL_PROC_FORWARDS_LIMIT ?= 2.3
# N classes whose merge answers the merge of what it holds or an Array
# literal, and a String pushed into what the outermost answers
# (test/scale/merge_answer_cycles.sh), compiled to C at N=20 and N=40: the
# whole compile's counted work. Every merge is a source of every merge call,
# a cycle through all N; a boxed-Array source walk that kept no record for a
# visit that came back to one still running walked the cycle again on each
# path into it (152M at N=20, N=40 past a minute); 2.82x with the record
# kept (widen_boxed_array_sources). Each compile runs under a CPU-time limit.
MERGE_ANSWER_CYCLES_LIMIT ?= 3.5
# N methods each reading `row[0]` off the elements of an Array local that
# may hold a Struct class, an Array, or a class with its own `[]`, beside N
# constants of a 300-element literal that grow the table
# (test/scale/boxed_class_aref.sh), compiled to C at N=100 and N=200: the
# methods' emission's counted work (cg_methods). The boxed `[]`
# (emit_boxed_class_aref) re-enters its call under the name `new` and puts
# the name and index_ctor back; the next boxed call then walked the whole
# table to ask whether the program names BasicObject
# (program_has_basic_object) and whether the Array's local is handed on
# (pivs_local_escapes): 3.43x at 2x the methods, 3.02x and 3.20x with one
# of the two kept across the re-entry, 2.08x with both. The limit sits
# between them.
BOXED_CLASS_AREF_LIMIT ?= 2.5
# N instance methods of a class a subclass inherits, each reading `row[i]`
# three times off a block parameter that may hold a Struct class, an Array
# or a class with its own `[]`, each read beside a call of a method of its
# own that the subclass overrides (test/scale/boxed_aref_self_calls.sh),
# compiled to C at N=100 and N=200: the methods' emission's counted work
# (cg_methods). The boxed `[]` re-enters its call under the name `new` and
# puts it back; the dispatch on self after it asked
# cplan_scope_runs_only_inherited, whose facts (self_only_facts) walked
# every method's body again after any call's rename: 2.62x at 2x the
# methods, 2.00x with the renames of names the facts do not read kept.
BOXED_AREF_SELF_CALLS_LIMIT ?= 2.3
# N classes of one body whose method appends to an ivar what a call of the
# class's own method answers, that method calling a second and the second
# a third (test/scale/mutator_arg_methods.sh), compiled to C at N=40 and
# N=80: desugar_mutator_recv_rebind's counted work. It asks whether a
# method the argument calls assigns the ivar, by name, to a depth of two
# calls, and each name has N methods: 15.59x at 2x the classes
# where each call of a name asked every method of the name again (N^3
# bodies per append), 2.00x with a name's answer kept for the run
# of the pass (mrr_callee_assigns). Each compile runs under a CPU-time limit.
MUTATOR_ARG_METHODS_LIMIT ?= 2.6
# N classes under one base with class methods named like Enumerable's, a
# lookup answering any of them as a Class value, and N methods calling
# select, find and count with a block on a boxed value that may hold one
# (test/scale/boxed_class_enum_calls.sh), compiled to C at N=80 and N=160:
# desugar_builtin_enum_calls' counted work. Each call it split into a
# Module arm and the builtin's copy added nodes and moved the block, and
# the next call's question whether its receiver may hold such a Class value
# (poly_recv_cmethod_answers) built the receiver walk's indexes for the
# whole program again: 3.75x at 2x the classes and methods; 2.22x with the
# calls yet to come all asked at the first ask after a rewrite. Each call
# then asked every class whether it takes an arm of its own, which was most
# of the pass once its other steps were indexed: 2.87x; 1.95x with the
# classes that may listed once per name (enum_arm_classes). The limit sits
# between them.
BOXED_CLASS_ENUM_CALLS_LIMIT ?= 2.8
# N classes, each with a class method making ten calls through other
# classes' constants, in a program that requires the ffi package and has a
# module extending FFI::Library (test/scale/ffi_library_calls.sh), compiled
# to C at N=400 and N=800: the work of the desugar-register and class
# structure phases less the work of the same classes without the package
# and the module (`plain`). Each question whether a name is such a module,
# asked for each class definition and each call on a constant, walked the
# whole table (ffi_library_module): 2.90x at 2x the classes; 1.77x with the
# names found once for each state of the table. The limit sits between
# them. Both FFI legs run where the counting compiler's C links
# packages/ffi/sp_ffi.o (its link marker), whatever the header probe above
# found, and a line names the reason where they don't.
FFI_LIBRARY_CALLS_LIMIT ?= 2.3
# N bare calls of a function a module extending FFI::Library attaches under
# a name it computes, from a method of a class that includes the module
# (test/scale/ffi_dynamic_calls.sh "N bare"), compiled to C at N=512 and
# N=1024: the class structure phase's work. Each call the pass rewrites adds
# nodes, and a question whether a class is such a module asked after it
# walked the grown table: 2.26x at 2x the calls, or 1.88x where each class on
# the reach was asked with a walk of its own; 1.30x with each class's answer
# found once for the pass (rewrite_ffi_dynamic_calls). The limit sits
# between them. (Calls on the module itself, `Dyn.abs(-1)`, also walk the
# table in ffi_sclass_defines, as both did, so their ratio tells neither.)
FFI_DYNAMIC_CALLS_LIMIT ?= 1.6
# N methods exercising nullable-key/value Hash widening across literals,
# local index stores (with a copy), and returned Hash literals
# (test/scale/widen_nullable_hashes.sh), compiled to C at N=50 and N=100:
# the reconcile-check phase's work. Rescanning escapes, writes, copies,
# block parameters, and reads per Hash site grew as 3.53x at 2x the methods;
# 2.00x with batched WnhSlots passes and indexed call/write/parent lookups.
# The limit sits between them.
WIDEN_NULLABLE_HASHES_LIMIT ?= 2.5
# N live methods each appending to a String local with `<<`
# (test/scale/string_shl_storage.sh), compiled to C at N=200 and N=400:
# the storage phase's work. Checking each `<<` site walked the whole table
# for the local's writes and earlier `<<` sites: 3.71x at 2x the methods;
# 2.00x with an_calls_named_first("<<"), comp_lvw_first_sc, and a seen set.
# The limit sits between them.
STRING_SHL_STORAGE_LIMIT ?= 2.5
# N classes whose ivar widens to poly under --int-overflow=promote while their
# <=> reader widens in an_phase_reconcile_check
# (test/scale/reconcile_widening.sh), compiled to C at N=100 and N=200: the
# reconcile-check phase's work. Scanning all CallNodes per widened scope grew
# as 3.11x at 2x N; walking each widened name's calls once per round with a
# widened_sc[] bitmap keeps it linear (2.13x at 2x N).
RECONCILE_WIDENING_LIMIT ?= 2.5
# N methods each binding its own parameter to a row of one ivar's Arrays
# (test/scale/container_literal_binds.sh), compiled to C at N=200 and N=400:
# the method-backstops phase's work, where the bindings ask the literals the
# rows may be. Kept only until the next binding that set a parameter's type,
# their walks were asked again after each: 2.96x at 2x the methods; 2.00x
# kept while what the walk reads stands (container_kept). Each method's
# `x.size` on a boxed value also asks whether the program makes an endless
# Range or an Enumerator of no fixed size: 3.82x where each ask walked every
# call of the program for the nodes that may (an_open_range_sites).
CONTAINER_LITERAL_BINDS_LIMIT ?= 2.3
# N exclusive-arm `unless defined?(C_i)` guards
# (test/scale/engine_absent_guards.sh), compiled to C at N=100 and N=200:
# the desugar-register phase's work. Scanning the full table with
# nt_subtree_contains per guard grew as 3.34x at 2x N; nt_parents / nt_within
# and the lazy EngineAbsIx index keep it linear (2.10x at 2x N).
ENGINE_ABSENT_GUARDS_LIMIT ?= 2.6
# N class methods that each call `size`, a name an attr_reader makes, in a
# block, and a class-body call of a method that calls them all, beside a
# to_s that writes (test/scale/held_code_asks.sh), compiled to C at N=100
# and N=200: the desugar-register phase's work. The load record asks what
# each body may define while the call is asked; a builtin `size` may run the
# program's stored code, a walk of every block (lr_held_code_defines), and
# each dispatching node asks what the runtime may call back
# (lr_callbacks_define). Each kept only while no def was asked, they were
# asked again for each body and each node: 7.75x at 2x the methods; 1.97x
# kept until the outermost def ask ends (lr_asked_drop). The limit sits
# between them.
HELD_CODE_ASKS_LIMIT ?= 2.3
# N methods of five `k.class_eval { }` each, k a class only the run knows
# (test/scale/class_value_class_evals.sh), compiled to C at N=200 and N=400:
# each call asks whether the program defines a class_eval of its own, in every
# round. Read off every node of the program that made the whole compile's work
# 2.50x; asked once for a name in a pass it is 2.02x (program_defines_eval).
CLASS_VALUE_CLASS_EVALS_LIMIT ?= 2.25
# N classes with a method `score` each (half on a parent class with a
# subclass) and N reading calls of another class's `score`
# (test/scale/unread_name_sites.sh), compiled to C at N=200 and N=400: the
# unread-returns phase's work. Each reading call asks of each `score`
# whether its receiver may reach it, so the work is quadratic (3.80x at 2x
# N); scanning every class for the method's class family per ask made it
# cubic (7.75x, 20 s at N=2000), where its parent chain and subclass tree
# are enough (cplan_value_may_reach).
UNREAD_NAME_SITES_LIMIT ?= 5.0
# N classes, 40 methods another class defines twice and 40 calls of
# `k.method_defined?(m)` with k and m known only at run time
# (test/scale/method_defined_readers.sh), compiled to C at N=200 and N=400:
# the work before the fixpoint, where the presence survey asks which classes
# hold a version of each name. Walking every class for each call and name
# made it 1.78x; one kept list a name is 1.36x (ver_next_class).
METHOD_DEFINED_READERS_LIMIT ?= 1.6
# N classes that each call a macro of Module whose method_defined? takes a
# name known only at run time (test/scale/class_method_defined.sh), compiled
# to C at N=200 and N=400. Each class's copy of the call asked each versioned
# name of the program, 2.67x at 2x the classes; the names that the class's
# chain may hold (ver_names_of_class) are 2.01x.
CLASS_METHOD_DEFINED_LIMIT ?= 2.3
# N class-body macros, each a define_method of a computed name with a block
# that calls nothing, each called once (test/scale/computed_definer_macros.sh),
# compiled to C at N=200 and N=400: the desugar-register phase's work. The
# scope walk makes each such define_method in a method body a NameError in
# place, and the next one asks where the program defines a method of its
# name (an_user_method_kinds), a table kept while the node table holds:
# built again after each edit, 2.63x at 2x the macros; kept across an edit
# that cuts nothing it holds (umk_edit_begin), 2.13x. The limit sits
# between them.
COMPUTED_DEFINER_MACROS_LIMIT ?= 2.4
# N classes each handing a parameter to define_method
# (test/scale/definer_param_names.sh), compiled at N=200 and N=400.
DEFINER_PARAM_NAMES_LIMIT ?= 2.7
# N classes that each define a method of one name, call it on a bare `new` in a
# class method and define it again (test/scale/bare_new_versions.sh), compiled
# to C at N=200 and N=400. Asking each such call of each class that defines the
# name made it 5.8x; asking the class it stands in and those below it is 2.05x.
BARE_NEW_VERSIONS_LIMIT ?= 2.5
# N classes each writing its own ivar in initialize and calling NilClass
# methods on a typed object local and ivar reader
# (test/scale/nilable_object_nil_methods.sh), compiled to C at N=100 and N=200:
# desugar_nilable_object_nil_methods' counted work. Scanning all AST nodes per
# round and scanning all local writes, ivar writes, and `new` calls per
# candidate grew as 3.08x at 2x N; indexing candidates by name, local writes by
# (scope, name), ivar writes by name, and `new` calls by class keeps it linear
# (1.99x at 2x N). The limit sits between them.
NILABLE_OBJECT_NIL_METHODS_LIMIT ?= 2.5
# One breaking Enumerator#map call (splicing __enumw_map) beside a short
# fixpoint chain and N unrelated calls (test/scale/enum_walk_calls.sh),
# compiled to C at N=200 and N=800: desugar_enum_walk_calls' counted work.
# Scanning every CallNode per fixpoint round grew as 2.58x at 4x unrelated
# calls; indexing LR_ENUM_WALK names and stamp-caching candidates keeps it
# constant (1.00x). The limit sits between them.
ENUM_WALK_CALLS_LIMIT ?= 1.8
# A program defining its own `print` beside a 0-arg `print` call, a short
# fixpoint chain, and N unrelated calls (test/scale/print_last_line.sh),
# compiled to C at N=200 and N=800: desugar_print_last_line's counted work.
# Scanning the whole AST in program_may_define_print per round grew as 3.83x
# at 4x unrelated calls; indexing definer calls and stamp-caching the answer
# keeps it constant (1.00x). The limit sits between them.
PRINT_LAST_LINE_LIMIT ?= 1.8
# N defs in one class (test/scale/alias_runtime_names.sh), and the same beside
# an alias_method whose new name is known only at run time, compiled to C at
# N=800 and N=1600: desugar_alias_runtime_names's counted work. Gathering the
# names in a list searched per def grew as 3.9x at 2x; returning at once
# without such a call, and hashing the names with one, grow as 2.00x. The
# limit sits between them.
ALIAS_RUNTIME_NAMES_LIMIT ?= 2.8
# One slice_before(proc) call beside a short fixpoint chain and N unrelated
# calls (test/scale/slice_callable_pattern.sh), compiled to C at N=200 and
# N=800: desugar_slice_callable_pattern's counted work. Scanning every CallNode
# per round grew as 3.77x at 4x unrelated calls; indexing slice_before and
# slice_after via an_calls_named_first keeps it constant (1.00x). The limit
# sits between them.
SLICE_CALLABLE_PATTERN_LIMIT ?= 1.8
# N exception classes with attribute writers and a method per class that writes
# them on a rescued value (test/scale/exc_attr_writers.sh), compiled to C at
# N=100 and N=200. Asking each class at each call whether the write reaches its
# writer, over the program's call names again, grew as 6.40x at 2x the classes;
# kept per name (exc_writer_classes) it is 2.78x. The limit sits between them.
EXC_ATTR_WRITERS_LIMIT ?= 3.5
# StandardError reopened with a method, N subclasses that make it private and
# N respond_to? of its name on a rescued value
# (test/scale/exc_private_responds.sh), compiled to C at N=100 and N=200.
# Asking each class at each call, over the class bodies again, grew as 5.21x
# at 2x the classes and calls; kept per name (cplan_exc_respond) it is 2.97x.
# The limit sits between them.
EXC_PRIVATE_RESPONDS_LIMIT ?= 3.9
# N classes of a class method each, a respond_to? of a name only the run knows
# on their class objects, and one class that extends a module
# (test/scale/extended_class_responds.sh), compiled to C at N=400 and N=800.
# The extend made every class a candidate for every name, each asked for the
# versions its class side holds, 2.49x at 2x the classes; one class answers for
# all whose chain reads only the shared tail (ver_cside_steps), 2.22x. The
# counts repeat exactly, so the limit sits between them.
EXTENDED_CLASS_RESPONDS_LIMIT ?= 2.35
# N classes under two modules, each read four times through a path from the
# top (test/scale/const_path_reads.sh), compiled to C at N=250 and N=500:
# desugar_dyn_parent_class_leaf's counted work. Counting every class's name
# for each name of each path, before asking whether the path's root holds a
# value, grew as 3.96x at 2x the classes and paths; with the root asked first
# (dyn_path_value_root) it is 2.00x. The limit sits between them.
CONST_PATH_READS_LIMIT ?= 2.8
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
scale-test: $(SPINEL_WORK) $(filter packages/ffi/sp_ffi.o,$(BUNDLED_NATIVE_OBJS))
	@sh test/scale/mixin_dag.sh $(SPINEL_WORK)
	@tmp=$$(mktemp -d /tmp/spinel-scale.XXXXXX); \
	gen () { sh test/scale/$$1.sh $$2 > "$$tmp/$$3" && test -s "$$tmp/$$3" || \
	  { echo "scale-test: FAIL (test/scale/$$1.sh $$2 failed or wrote no program)"; rm -rf "$$tmp"; exit 1; }; }; \
	sw () { o=$$($(SPINEL_WORK_RUN) "$$@" 2>&1); r=$$?; \
	  if [ $$r -ne 0 ]; then echo "scale-test: FAIL (spinel-work exited $$r: $$*)" >&2; echo "$$o" | tail -3 >&2; return 1; fi; \
	  echo "$$o" | sed -n 's/^spinel-work: \([1-9]\)/\1/p'; }; \
	sws () { st="$$1"; shift; o=$$($(SPINEL_WORK_RUN) "$$@" 2>&1); r=$$?; \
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
	gen symbol_walk_mutations 3000 swm.rb; \
	( ulimit -t 20; $(SPINEL_WORK) -c -o "$$tmp/swm.c" "$$tmp/swm.rb" ) >/dev/null 2>&1 || \
	  { rm -rf "$$tmp"; echo "scale-test: FAIL (a Symbol walk read every container-changing call for each local it reached, see psb_mutations)"; exit 1; }; \
	( ulimit -t 20; $(SPINEL_WORK) -c -o "$$tmp/bch.c" test/share/bang_chain_held_receiver.rb ) >/dev/null 2>&1 || \
	  { rm -rf "$$tmp"; echo "scale-test: FAIL (a bang chain over a held receiver was asked once per path to each link, see strbuf_bang_self_local)"; exit 1; }; \
	( ulimit -t 20; $(SPINEL_WORK) -c -o "$$tmp/acl.c" test/string_append_chain_long.rb ) >/dev/null 2>&1 || \
	  { rm -rf "$$tmp"; echo "scale-test: FAIL (repr_of of a link of an append chain asked repr_of of the link below it twice, see repr_recv_boxed and strh_handle_call)"; exit 1; }; \
	d=$$(awk '{ d = 0; m = 0; n = split($$0, ch, ""); for (i = 1; i <= n; i++) { if (ch[i] == "(" || ch[i] == "{") { d++; if (d > m) m = d } else if (ch[i] == ")" || ch[i] == "}") d-- } if (m > mx) mx = m } END { print mx + 0 }' "$$tmp/acl.c"); \
	[ "$$d" -le 64 ] || \
	  { rm -rf "$$tmp"; echo "scale-test: FAIL (a hundred-link append chain nests $$d levels deep in its C: the links past the 64th nested one inside the next, which clang's parser refuses, see str_append_chain)"; exit 1; }; \
	( ulimit -t 20; $(SPINEL_WORK) -c -o "$$tmp/ccl.c" test/string_concat_chain_long.rb ) >/dev/null 2>&1 || \
	  { rm -rf "$$tmp"; echo "scale-test: FAIL (a concat chain's receiver was emitted twice per link, see emit_recv_snapshot)"; exit 1; }; \
	gen shovel_chain 3000 shc.rb; \
	( ulimit -t 20; ulimit -s 8192 && $(SPINEL_WORK) -c -o "$$tmp/shc.c" "$$tmp/shc.rb" ) >"$$tmp/shc.log" 2>&1 || \
	  { r=$$?; tail -5 "$$tmp/shc.log"; rm -rf "$$tmp"; echo "scale-test: FAIL (a 3000-link << chain did not compile with an 8 MiB stack, exit $$r; 139 is SIGSEGV, possibly a stack overflow from a walk that takes a frame per link of a receiver chain, see nn_visit_call_chain)"; exit 1; }; \
	for f in poly_user_operator_nested_arg builtin_arm_results; do \
	  ( ulimit -t 20; $(SPINEL_WORK) -c -o "$$tmp/$$f.c" test/$$f.rb ) >/dev/null 2>&1 || \
	    { rm -rf "$$tmp"; echo "scale-test: FAIL (repeated inference of nested builtin arguments in $$f)"; exit 1; }; \
	done; \
	gen str_chain 100 k1.rb; gen str_chain 400 k4.rb; \
	ka=$$(sw --emit-rbs -o "$$tmp/k1.rbs" "$$tmp/k1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	kb=$$(sw --emit-rbs -o "$$tmp/k4.rbs" "$$tmp/k4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen engine_folds 4000 e4.rb; gen engine_folds 8000 e8.rb; \
	ea=$$(sw -c -o "$$tmp/e4.c" "$$tmp/e4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	eb=$$(sw -c -o "$$tmp/e8.c" "$$tmp/e8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen answer_call_chain 6 acc6.rb; gen answer_call_chain 12 acc12.rb; \
	acca=$$(sw -c -o "$$tmp/acc6.c" "$$tmp/acc6.rb") || { rm -rf "$$tmp"; exit 1; }; \
	accb=$$(sw -c -o "$$tmp/acc12.c" "$$tmp/acc12.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen block_call_chain 10 bcc10.rb; gen block_call_chain 20 bcc20.rb; \
	( ulimit -t 20; $(SPINEL_WORK) -c -o "$$tmp/bcc20.c" "$$tmp/bcc20.rb" ) >/dev/null 2>&1 || \
	  { rm -rf "$$tmp"; echo "scale-test: FAIL (a chain of block calls read the links below each link again, see g_prmemo and a_call_lifts_block)"; exit 1; }; \
	bcca=$$(sw -c -o "$$tmp/bcc10.c" "$$tmp/bcc10.rb") || { rm -rf "$$tmp"; exit 1; }; \
	bccb=$$(sw -c -o "$$tmp/bcc20.c" "$$tmp/bcc20.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen nil_elem_mark_chain 4 nem4.rb; gen nil_elem_mark_chain 8 nem8.rb; \
	nema=$$(sw -c -o "$$tmp/nem4.c" "$$tmp/nem4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	nemb=$$(sw -c -o "$$tmp/nem8.c" "$$tmp/nem8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen seed_value_chain 3 svc3.rb; gen seed_value_chain 6 svc6.rb; \
	svca=$$(sw -c -o "$$tmp/svc3.c" "$$tmp/svc3.rb") || { rm -rf "$$tmp"; exit 1; }; \
	svcb=$$(sw -c -o "$$tmp/svc6.c" "$$tmp/svc6.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen method_leaves_alias 200 mla2.rb; gen method_leaves_alias 400 mla4.rb; \
	mlaa=$$(sw -c -o "$$tmp/mla2.c" "$$tmp/mla2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	mlab=$$(sw -c -o "$$tmp/mla4.c" "$$tmp/mla4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen object_overrides 200 oo2.rb; gen object_overrides 400 oo4.rb; \
	ooa=$$(sw -c -o "$$tmp/oo2.c" "$$tmp/oo2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	oob=$$(sw -c -o "$$tmp/oo4.c" "$$tmp/oo4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen proc_reach_dag 4 prd4.rb; gen proc_reach_dag 8 prd8.rb; \
	prda=$$(sw -c -o "$$tmp/prd4.c" "$$tmp/prd4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	prdb=$$(sw -c -o "$$tmp/prd8.c" "$$tmp/prd8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	abs=; if [ -f "$(RBS_INC)/rbs/parser.h" ]; then \
	  gen arr_box_seed_dag 2 abs2.rb; gen arr_box_seed_dag 4 abs4.rb; \
	  absa=$$(sw -c -o "$$tmp/abs2.c" "$$tmp/abs2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	  grep -q 'sp_IntArray \* sp_top(' "$$tmp/abs2.c" || { echo "scale-test: FAIL (counting compiler did not apply inline RBS seed for arr_box_seed_dag)"; rm -rf "$$tmp"; exit 1; }; \
	  absb=$$(sw -c -o "$$tmp/abs4.c" "$$tmp/abs4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	  grep -q 'sp_IntArray \* sp_top(' "$$tmp/abs4.c" || { echo "scale-test: FAIL (counting compiler did not keep inline RBS seed for arr_box_seed_dag N=4)"; rm -rf "$$tmp"; exit 1; }; \
	  abs=1; \
	else echo "scale-test: arr_box_seed_dag skipped (no rbs parser)"; fi; \
	gen nullable_elem_dag 2 ned2.rb; gen nullable_elem_dag 4 ned4.rb; \
	neda=$$(sw -c -o "$$tmp/ned2.c" "$$tmp/ned2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	nedb=$$(sw -c -o "$$tmp/ned4.c" "$$tmp/ned4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen src_walk_dag 2 swd2.rb; gen src_walk_dag 4 swd4.rb; \
	swda=$$(sw -c -o "$$tmp/swd2.c" "$$tmp/swd2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	swdb=$$(sw -c -o "$$tmp/swd4.c" "$$tmp/swd4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen send_container_chain 12 scc12.rb; gen send_container_chain 24 scc24.rb; \
	scca=$$(sw -c -o "$$tmp/scc12.c" "$$tmp/scc12.rb") || { rm -rf "$$tmp"; exit 1; }; \
	sccb=$$(sw -c -o "$$tmp/scc24.c" "$$tmp/scc24.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen send_container_fanout 50 scf50.rb; gen send_container_fanout 100 scf100.rb; \
	scfa=$$(sw -c -o "$$tmp/scf50.c" "$$tmp/scf50.rb") || { rm -rf "$$tmp"; exit 1; }; \
	scfb=$$(sw -c -o "$$tmp/scf100.c" "$$tmp/scf100.rb") || { rm -rf "$$tmp"; exit 1; }; \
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
	gen concern_hooks 100 cnh1.rb; gen concern_hooks 200 cnh2.rb; \
	cnha=$$(sw -c -o "$$tmp/cnh1.c" "$$tmp/cnh1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	cnhb=$$(sw -c -o "$$tmp/cnh2.c" "$$tmp/cnh2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen table_loop_consts 200 tl2.rb; gen table_loop_consts 400 tl4.rb; \
	tla=$$(sw -c -o "$$tmp/tl2.c" "$$tmp/tl2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	tlb=$$(sw -c -o "$$tmp/tl4.c" "$$tmp/tl4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen yield_super_calls 200 ys2.rb; gen yield_super_calls 400 ys4.rb; \
	ysa=$$(sw -c -o "$$tmp/ys2.c" "$$tmp/ys2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	ysb=$$(sw -c -o "$$tmp/ys4.c" "$$tmp/ys4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen class_ivars 100 civ1.rb; gen class_ivars 200 civ2.rb; \
	civa=$$(sw -c -o "$$tmp/civ1.c" "$$tmp/civ1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	civb=$$(sw -c -o "$$tmp/civ2.c" "$$tmp/civ2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen class_macros 100 m1.rb; gen class_macros 200 m2.rb; \
	ma=$$(sw -c -o "$$tmp/m1.c" "$$tmp/m1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	mb=$$(sw -c -o "$$tmp/m2.c" "$$tmp/m2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen class_macros_one "2000 written" o1.rb; gen class_macros_one 2000 o2.rb; \
	oa=$$(sw -c -o "$$tmp/o1.c" "$$tmp/o1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	ob=$$(sw -c -o "$$tmp/o2.c" "$$tmp/o2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen const_collisions 400 cc4.rb; gen const_collisions 800 cc8.rb; \
	ccs="prepare_class_headers elab_prov_apply elab_header_owner qualify_colliding_reads elab_const_keys"; \
	cca=$$(sws "$$ccs" -c -o "$$tmp/cc4.c" "$$tmp/cc4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	ccb=$$(sws "$$ccs" -c -o "$$tmp/cc8.c" "$$tmp/cc8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen const_fall_out 200 cfo1.rb; gen const_fall_out 400 cfo2.rb; \
	cfoa=$$(sw -c -o "$$tmp/cfo1.c" "$$tmp/cfo1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	cfob=$$(sw -c -o "$$tmp/cfo2.c" "$$tmp/cfo2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen class_macro_state 200 cs2.rb; gen class_macro_state 400 cs4.rb; \
	csa=$$(sw -c -o "$$tmp/cs2.c" "$$tmp/cs2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	csb=$$(sw -c -o "$$tmp/cs4.c" "$$tmp/cs4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen class_macro_ivars 200 cv2.rb; gen class_macro_ivars 400 cv4.rb; \
	cva=$$(sw -c -o "$$tmp/cv2.c" "$$tmp/cv2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	cvb=$$(sw -c -o "$$tmp/cv4.c" "$$tmp/cv4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen class_macro_left_calls 100 ml1.rb; gen class_macro_left_calls 200 ml2.rb; \
	mla=$$(sw -c -o "$$tmp/ml1.c" "$$tmp/ml1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	mlb=$$(sw -c -o "$$tmp/ml2.c" "$$tmp/ml2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen dot_forwarders 200 df2.rb; gen dot_forwarders 400 df4.rb; \
	dfa=$$(sw -c -o "$$tmp/df2.c" "$$tmp/df2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	dfb=$$(sw -c -o "$$tmp/df4.c" "$$tmp/df4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen nested_sends 2 nd2.rb; gen nested_sends 4 nd4.rb; \
	nda=$$(sw -c -o "$$tmp/nd2.c" "$$tmp/nd2.rb") && ndb=$$(sw -c -o "$$tmp/nd4.c" "$$tmp/nd4.rb") && \
	gen cond_defs 200 q2.rb; gen cond_defs 400 q4.rb; \
	qa=$$(sw -c -o "$$tmp/q2.c" "$$tmp/q2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	qb=$$(sw -c -o "$$tmp/q4.c" "$$tmp/q4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen uncalled_definer 200 ud2.rb; gen uncalled_definer 400 ud4.rb; \
	uda=$$(sw -c -o "$$tmp/ud2.c" "$$tmp/ud2.rb") && udb=$$(sw -c -o "$$tmp/ud4.c" "$$tmp/ud4.rb") || { rm -rf "$$tmp"; exit 1; }; \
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
	gen mm_conversions "20 mm" mcx2.rb; gen mm_conversions "40 mm" mcx4.rb; \
	gen mm_conversions "20 plain" mcy2.rb; gen mm_conversions "40 plain" mcy4.rb; \
	mcxa=$$(sw -c -o "$$tmp/mcx2.c" "$$tmp/mcx2.rb") && mcxb=$$(sw -c -o "$$tmp/mcx4.c" "$$tmp/mcx4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	mcya=$$(sw -c -o "$$tmp/mcy2.c" "$$tmp/mcy2.rb") && mcyb=$$(sw -c -o "$$tmp/mcy4.c" "$$tmp/mcy4.rb") || { rm -rf "$$tmp"; exit 1; }; \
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
	gen dispatch_table_local 1000 dt1.rb; gen dispatch_table_local 2000 dt2.rb; \
	gen dispatch_table_local "1000 plain" dp1.rb; gen dispatch_table_local "2000 plain" dp2.rb; \
	dta=$$(sw -c -o "$$tmp/dt1.c" "$$tmp/dt1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	dtb=$$(sw -c -o "$$tmp/dt2.c" "$$tmp/dt2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	dpa=$$(sw -c -o "$$tmp/dp1.c" "$$tmp/dp1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	dpb=$$(sw -c -o "$$tmp/dp2.c" "$$tmp/dp2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen own_method_writes 400 om4.rb; gen own_method_writes 800 om8.rb; \
	oma=$$(sw -c -o "$$tmp/om4.c" "$$tmp/om4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	omb=$$(sw -c -o "$$tmp/om8.c" "$$tmp/om8.rb") || { rm -rf "$$tmp"; exit 1; }; \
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
	gen rescue_shared_name 200 rsn2.rb; gen rescue_shared_name 800 rsn8.rb; \
	rsna=$$(sws an_class_structure -c -o "$$tmp/rsn2.c" "$$tmp/rsn2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	rsnb=$$(sws an_class_structure -c -o "$$tmp/rsn8.c" "$$tmp/rsn8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen missing_method_sites 400 mm4.rb; gen missing_method_sites 800 mm8.rb; \
	mma=$$(sws desugar_missing_method_calls -c -o "$$tmp/mm4.c" "$$tmp/mm4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	mmb=$$(sws desugar_missing_method_calls -c -o "$$tmp/mm8.c" "$$tmp/mm8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen long_chain_asks 400 lk4.rb; gen long_chain_asks 800 lk8.rb; \
	lka=$$(sws desugar_missing_method_calls -c -o "$$tmp/lk4.c" "$$tmp/lk4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	lkb=$$(sws desugar_missing_method_calls -c -o "$$tmp/lk8.c" "$$tmp/lk8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	drga=$$(sws an_desugar_register -c -o "$$tmp/lk4.c" "$$tmp/lk4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	drgb=$$(sws an_desugar_register -c -o "$$tmp/lk8.c" "$$tmp/lk8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen const_get_classes "100 one" cgo.rb; gen const_get_classes 100 cgk.rb; \
	cgo=$$(sw -c -o "$$tmp/cgo.c" "$$tmp/cgo.rb") || { rm -rf "$$tmp"; exit 1; }; \
	cgk=$$(sw -c -o "$$tmp/cgk.c" "$$tmp/cgk.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen refl_method_table 200 rt2.rb; gen refl_method_table 400 rt4.rb; \
	rta=$$(sws cg_refl_method_defined -c -o "$$tmp/rt2.c" "$$tmp/rt2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	rtb=$$(sws cg_refl_method_defined -c -o "$$tmp/rt4.c" "$$tmp/rt4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen mutator_arg_methods 40 ma4.rb; gen mutator_arg_methods 80 ma8.rb; \
	maa=$$(ulimit -t 20; sws desugar_mutator_recv_rebind -c -o "$$tmp/ma4.c" "$$tmp/ma4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	mab=$$(ulimit -t 20; sws desugar_mutator_recv_rebind -c -o "$$tmp/ma8.c" "$$tmp/ma8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen cmethod_cycles 20 cy2.rb; gen cmethod_cycles 40 cy4.rb; \
	cya=$$(ulimit -t 20; sw -c -o "$$tmp/cy2.c" "$$tmp/cy2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	cyb=$$(ulimit -t 20; sw -c -o "$$tmp/cy4.c" "$$tmp/cy4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen local_proc_forwards 800 lp8.rb; gen local_proc_forwards 1600 lp16.rb; \
	lpfa=$$(sw -c -o "$$tmp/lp8.c" "$$tmp/lp8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	lpfb=$$(sw -c -o "$$tmp/lp16.c" "$$tmp/lp16.rb") || { rm -rf "$$tmp"; exit 1; }; \
	awk -v a="$$lpfa" -v b="$$lpfb" -v lim="$(LOCAL_PROC_FORWARDS_LIMIT)" 'BEGIN { if (a <= 0 || b <= 0) exit 1; r = b / a; \
	  printf "scale-test: work at 2x the local-proc block passes is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a question about a forwarded local indexed the program again after each rewrite: see fwa_fill)"; rm -rf "$$tmp"; exit 1; }; \
	gen block_forward_cycles 20 bf2.rb; gen block_forward_cycles 40 bf4.rb; \
	bfa=$$(ulimit -t 20; sw -c -o "$$tmp/bf2.c" "$$tmp/bf2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	bfb=$$(ulimit -t 20; sw -c -o "$$tmp/bf4.c" "$$tmp/bf4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen merge_answer_cycles 20 mc2.rb; gen merge_answer_cycles 40 mc4.rb; \
	mca=$$(ulimit -t 20; sw -c -o "$$tmp/mc2.c" "$$tmp/mc2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	mcb=$$(ulimit -t 20; sw -c -o "$$tmp/mc4.c" "$$tmp/mc4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen boxed_class_aref 100 ba1.rb; gen boxed_class_aref 200 ba2.rb; \
	baa=$$(sws cg_methods -c -o "$$tmp/ba1.c" "$$tmp/ba1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	bab=$$(sws cg_methods -c -o "$$tmp/ba2.c" "$$tmp/ba2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen boxed_aref_self_calls 100 bs1.rb; gen boxed_aref_self_calls 200 bs2.rb; \
	bsa=$$(sws cg_methods -c -o "$$tmp/bs1.c" "$$tmp/bs1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	bsb=$$(sws cg_methods -c -o "$$tmp/bs2.c" "$$tmp/bs2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen boxed_class_enum_calls 80 be1.rb; gen boxed_class_enum_calls 160 be2.rb; \
	bea=$$(sws desugar_builtin_enum_calls -c -o "$$tmp/be1.c" "$$tmp/be1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	beb=$$(sws desugar_builtin_enum_calls -c -o "$$tmp/be2.c" "$$tmp/be2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen widen_nullable_hashes 50 wnh5.rb; gen widen_nullable_hashes 100 wnh10.rb; \
	wnha=$$(sws an_reconcile_check -c -o "$$tmp/wnh5.c" "$$tmp/wnh5.rb") || { rm -rf "$$tmp"; exit 1; }; \
	wnhb=$$(sws an_reconcile_check -c -o "$$tmp/wnh10.c" "$$tmp/wnh10.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen string_shl_storage 200 shl2.rb; gen string_shl_storage 400 shl4.rb; \
	shla=$$(sws an_storage -c -o "$$tmp/shl2.c" "$$tmp/shl2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	shlb=$$(sws an_storage -c -o "$$tmp/shl4.c" "$$tmp/shl4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen reconcile_widening 100 rw1.rb; gen reconcile_widening 200 rw2.rb; \
	rwa=$$(sws an_reconcile_check --int-overflow=promote -c -o "$$tmp/rw1.c" "$$tmp/rw1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	rwb=$$(sws an_reconcile_check --int-overflow=promote -c -o "$$tmp/rw2.c" "$$tmp/rw2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen container_literal_binds 200 clb2.rb; gen container_literal_binds 400 clb4.rb; \
	clba=$$(sws an_method_backstops -c -o "$$tmp/clb2.c" "$$tmp/clb2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	clbb=$$(sws an_method_backstops -c -o "$$tmp/clb4.c" "$$tmp/clb4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen type_clone_sites 60 tc1.rb; gen type_clone_sites 120 tc2.rb; \
	tca=$$(sws make_type_clones -c -o "$$tmp/tc1.c" "$$tmp/tc1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	tcb=$$(sws make_type_clones -c -o "$$tmp/tc2.c" "$$tmp/tc2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	grep -q 'pick119_ts1(' "$$tmp/tc2.c" || { echo "scale-test: missing type clone"; rm -rf "$$tmp"; exit 1; }; \
	gen engine_absent_guards 100 eag1.rb; gen engine_absent_guards 200 eag2.rb; \
	eaga=$$(sws an_desugar_register -c -o "$$tmp/eag1.c" "$$tmp/eag1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	eagb=$$(sws an_desugar_register -c -o "$$tmp/eag2.c" "$$tmp/eag2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen held_code_asks 100 hca1.rb; gen held_code_asks 200 hca2.rb; \
	hcaa=$$(sws an_desugar_register -c -o "$$tmp/hca1.c" "$$tmp/hca1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	hcab=$$(sws an_desugar_register -c -o "$$tmp/hca2.c" "$$tmp/hca2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen class_value_class_evals 200 cce1.rb; gen class_value_class_evals 400 cce2.rb; \
	ccea=$$(sw -c -o "$$tmp/cce1.c" "$$tmp/cce1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	cceb=$$(sw -c -o "$$tmp/cce2.c" "$$tmp/cce2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen unread_name_sites 200 uns2.rb; gen unread_name_sites 400 uns4.rb; \
	unsa=$$(sws an_unread_returns -c -o "$$tmp/uns2.c" "$$tmp/uns2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	unsb=$$(sws an_unread_returns -c -o "$$tmp/uns4.c" "$$tmp/uns4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen method_defined_readers 200 mdr1.rb; gen method_defined_readers 400 mdr2.rb; \
	mdra=$$(sws an_pre_fixpoint -c -o "$$tmp/mdr1.c" "$$tmp/mdr1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	mdrb=$$(sws an_pre_fixpoint -c -o "$$tmp/mdr2.c" "$$tmp/mdr2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen class_method_defined 200 cmd1.rb; gen class_method_defined 400 cmd2.rb; \
	cmda=$$(sw -c -o "$$tmp/cmd1.c" "$$tmp/cmd1.rb") && cmdb=$$(sw -c -o "$$tmp/cmd2.c" "$$tmp/cmd2.rb") || exit 1; \
	gen computed_definer_macros 200 cdm1.rb; gen computed_definer_macros 400 cdm2.rb; \
	cdma=$$(sws an_desugar_register -c -o "$$tmp/cdm1.c" "$$tmp/cdm1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	cdmb=$$(sws an_desugar_register -c -o "$$tmp/cdm2.c" "$$tmp/cdm2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen definer_param_names 200 dp2.rb; gen definer_param_names 400 dp4.rb; \
	dpna=$$(sw -c -o "$$tmp/dp2.c" "$$tmp/dp2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	dpnb=$$(sw -c -o "$$tmp/dp4.c" "$$tmp/dp4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen bare_new_versions 200 bnv1.rb; gen bare_new_versions 400 bnv2.rb; \
	bnva=$$(sw -c -o "$$tmp/bnv1.c" "$$tmp/bnv1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	bnvb=$$(sw -c -o "$$tmp/bnv2.c" "$$tmp/bnv2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen nilable_object_nil_methods 100 nonm1.rb; gen nilable_object_nil_methods 200 nonm2.rb; \
	nonma=$$(sws desugar_nilable_object_nil_methods -c -o "$$tmp/nonm1.c" "$$tmp/nonm1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	nonmb=$$(sws desugar_nilable_object_nil_methods -c -o "$$tmp/nonm2.c" "$$tmp/nonm2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen enum_walk_calls 200 ewc1.rb; gen enum_walk_calls 800 ewc2.rb; \
	ewca=$$(sws desugar_enum_walk_calls -c -o "$$tmp/ewc1.c" "$$tmp/ewc1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	ewcb=$$(sws desugar_enum_walk_calls -c -o "$$tmp/ewc2.c" "$$tmp/ewc2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	grep -q '__enumw_map' "$$tmp/ewc2.c" || { echo "scale-test: missing __enumw_map rewrite"; rm -rf "$$tmp"; exit 1; }; \
	gen output_block_calls 200 obc1.rb; gen output_block_calls 400 obc2.rb; \
	obca=$$(sw -c -o "$$tmp/obc1.c" "$$tmp/obc1.rb") && obcb=$$(sw -c -o "$$tmp/obc2.c" "$$tmp/obc2.rb") || exit 1; \
	gen print_last_line 200 pll1.rb; gen print_last_line 800 pll2.rb; \
	plla=$$(sws desugar_print_last_line -c -o "$$tmp/pll1.c" "$$tmp/pll1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	pllb=$$(sws desugar_print_last_line -c -o "$$tmp/pll2.c" "$$tmp/pll2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen alias_runtime_names 800 arn1.rb; gen alias_runtime_names 1600 arn2.rb; \
	gen alias_runtime_names "800 run" arr1.rb; gen alias_runtime_names "1600 run" arr2.rb; \
	arna=$$(sws desugar_alias_runtime_names -c -o "$$tmp/arn1.c" "$$tmp/arn1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	arnb=$$(sws desugar_alias_runtime_names -c -o "$$tmp/arn2.c" "$$tmp/arn2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	arra=$$(sws desugar_alias_runtime_names -c -o "$$tmp/arr1.c" "$$tmp/arr1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	arrb=$$(sws desugar_alias_runtime_names -c -o "$$tmp/arr2.c" "$$tmp/arr2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	grep -q '__al_stale' "$$tmp/arr2.c" || { echo "scale-test: missing alias_method run-time name flags"; rm -rf "$$tmp"; exit 1; }; \
	gen slice_callable_pattern 200 scp1.rb; gen slice_callable_pattern 800 scp2.rb; \
	scpa=$$(sws desugar_slice_callable_pattern -c -o "$$tmp/scp1.c" "$$tmp/scp1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	scpb=$$(sws desugar_slice_callable_pattern -c -o "$$tmp/scp2.c" "$$tmp/scp2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen exc_attr_writers 100 eaw1.rb; gen exc_attr_writers 200 eaw2.rb; \
	gen exc_private_responds 100 epr1.rb; gen exc_private_responds 200 epr2.rb; \
	eawa=$$(sw -c -o "$$tmp/eaw1.c" "$$tmp/eaw1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	eawb=$$(sw -c -o "$$tmp/eaw2.c" "$$tmp/eaw2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	epra=$$(sw -c -o "$$tmp/epr1.c" "$$tmp/epr1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	eprb=$$(sw -c -o "$$tmp/epr2.c" "$$tmp/epr2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen extended_class_responds 400 ecr1.rb; gen extended_class_responds 800 ecr2.rb; \
	ecra=$$(sw -c -o "$$tmp/ecr1.c" "$$tmp/ecr1.rb") || { rm -rf "$$tmp"; exit 1; }; \
	ecrb=$$(sw -c -o "$$tmp/ecr2.c" "$$tmp/ecr2.rb") || { rm -rf "$$tmp"; exit 1; }; \
	gen const_path_reads 250 cpr1.rb; gen const_path_reads 500 cpr2.rb; \
	cpra=$$(sws desugar_dyn_parent_class_leaf -c -o "$$tmp/cpr1.c" "$$tmp/cpr1.rb") && \
	  cprb=$$(sws desugar_dyn_parent_class_leaf -c -o "$$tmp/cpr2.c" "$$tmp/cpr2.rb") || exit 1; \
	ffi=; if [ -n "$(filter 32,$(SPINEL_INT_BITS))" ]; then \
	  echo "scale-test: the FFI legs skipped (a 32-bit target: the ffi package lays out pointers and long as 64-bit)"; \
	else \
	  gen ffi_library_calls 400 lc4.rb; gen ffi_library_calls 800 lc8.rb; \
	  gen ffi_library_calls "400 plain" lp4.rb; gen ffi_library_calls "800 plain" lp8.rb; \
	  gen ffi_dynamic_calls "512 bare" ld5.rb; gen ffi_dynamic_calls "1024 bare" ld10.rb; \
	  lcs="an_desugar_register an_class_structure"; \
	  lca=$$(sws "$$lcs" -c -o "$$tmp/lc4.c" "$$tmp/lc4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	  if grep -q '^/\* SPINEL_LINK_OBJ: .*packages/ffi/sp_ffi\.o \*/$$' "$$tmp/lc4.c"; then ffi=1; \
	  else echo "scale-test: the FFI legs skipped (the counting compiler's C has no FFI link marker: the builtin FFI DSL answered)"; fi; \
	fi; \
	if [ -n "$$ffi" ]; then \
	  lcb=$$(sws "$$lcs" -c -o "$$tmp/lc8.c" "$$tmp/lc8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	  lpa=$$(sws "$$lcs" -c -o "$$tmp/lp4.c" "$$tmp/lp4.rb") || { rm -rf "$$tmp"; exit 1; }; \
	  lpb=$$(sws "$$lcs" -c -o "$$tmp/lp8.c" "$$tmp/lp8.rb") || { rm -rf "$$tmp"; exit 1; }; \
	  lda=$$(sws an_class_structure -c -o "$$tmp/ld5.c" "$$tmp/ld5.rb") || { rm -rf "$$tmp"; exit 1; }; \
	  ldb=$$(sws an_class_structure -c -o "$$tmp/ld10.c" "$$tmp/ld10.rb") || { rm -rf "$$tmp"; exit 1; }; \
	fi; \
	rm -rf "$$tmp"; \
	if [ -z "$$mla" ] || [ -z "$$mlb" ] || [ -z "$$wa" ] || [ -z "$$wb" ] || [ -z "$$fa" ] || [ -z "$$fb" ] || [ -z "$$pa" ] || [ -z "$$pb" ] || \
	   [ -z "$$ha" ] || [ -z "$$hb" ] || [ -z "$$ca" ] || [ -z "$$cb" ] || [ -z "$$sa" ] || [ -z "$$sb" ] || \
	   [ -z "$$ka" ] || [ -z "$$kb" ] || [ -z "$$ea" ] || [ -z "$$eb" ] || [ -z "$$ra" ] || [ -z "$$rb" ] || [ -z "$$ta" ] || [ -z "$$tb" ] || \
	   [ -z "$$xa" ] || [ -z "$$xb" ] || [ -z "$$ma" ] || [ -z "$$mb" ] || [ -z "$$oa" ] || [ -z "$$ob" ] || [ -z "$$qa" ] || [ -z "$$qb" ] || \
	   [ -z "$$yna" ] || [ -z "$$ynb" ] || [ -z "$$yta" ] || [ -z "$$ytb" ] || \
	   [ -z "$$uda" ] || [ -z "$$udb" ] || [ -z "$$sba" ] || [ -z "$$sbb" ] || \
	   [ -z "$$jia" ] || [ -z "$$jib" ] || [ -z "$$uea" ] || [ -z "$$ueb" ] || \
	   [ -z "$$jra" ] || [ -z "$$jrb" ] || [ -z "$$cnha" ] || [ -z "$$cnhb" ] || \
	   [ -z "$$sea" ] || [ -z "$$seb" ] || [ -z "$$spa" ] || [ -z "$$spb" ] || \
	   [ -z "$$cfoa" ] || [ -z "$$cfob" ] || \
	   [ -z "$$ica" ] || [ -z "$$icb" ] || [ -z "$$ipa" ] || [ -z "$$ipb" ] || \
	   [ -z "$$civa" ] || [ -z "$$civb" ] || \
	   [ -z "$$bca" ] || [ -z "$$bcb" ] || [ -z "$$bpa" ] || [ -z "$$bpb" ] || [ -z "$$cya" ] || [ -z "$$cyb" ] || \
	   [ -z "$$ysa" ] || [ -z "$$ysb" ] || \
	   [ -z "$$bfa" ] || [ -z "$$bfb" ] || [ -z "$$mca" ] || [ -z "$$mcb" ] || [ -z "$$baa" ] || [ -z "$$bab" ] || [ -z "$$bsa" ] || [ -z "$$bsb" ] || [ -z "$$bea" ] || [ -z "$$beb" ] || [ -z "$$wnha" ] || [ -z "$$wnhb" ] || [ -z "$$shla" ] || [ -z "$$shlb" ] || [ -z "$$rwa" ] || [ -z "$$rwb" ] || [ -z "$$clba" ] || [ -z "$$clbb" ] || [ -z "$$eaga" ] || [ -z "$$eagb" ] || [ -z "$$hcaa" ] || [ -z "$$hcab" ] || [ -z "$$nema" ] || [ -z "$$nemb" ] || [ -z "$$svca" ] || [ -z "$$svcb" ] || [ -z "$$mlaa" ] || [ -z "$$mlab" ] || [ -z "$$prda" ] || [ -z "$$prdb" ] || [ -z "$$neda" ] || [ -z "$$nedb" ] || [ -z "$$swda" ] || [ -z "$$swdb" ] || [ -z "$$bnva" ] || [ -z "$$bnvb" ] || [ -z "$$cdma" ] || [ -z "$$cdmb" ] || [ -z "$$nonma" ] || [ -z "$$nonmb" ] || [ -z "$$ewca" ] || [ -z "$$ewcb" ] || [ -z "$$plla" ] || [ -z "$$pllb" ] || [ -z "$$scpa" ] || [ -z "$$scpb" ] || [ -z "$$eawa" ] || [ -z "$$eawb" ] || [ -z "$$epra" ] || [ -z "$$eprb" ] || [ -z "$$ecra" ] || [ -z "$$ecrb" ] || [ -z "$$arna" ] || [ -z "$$arnb" ] || [ -z "$$arra" ] || [ -z "$$arrb" ]; then \
	  echo "scale-test: FAIL (the counting compiler reported no work count)"; exit 1; fi; \
	if [ -n "$$abs" ] && { [ -z "$$absa" ] || [ -z "$$absb" ]; }; then \
	  echo "scale-test: FAIL (the counting compiler reported no work count)"; exit 1; fi; \
	awk -v a="$$obca" -v b="$$obcb" 'BEGIN { if (a <= 0 || b <= 0) { print "scale-test: FAIL (no work count for test/scale/output_block_calls.sh)"; exit 1 } \
	  r = b / a; printf "scale-test: output-call block work at 2x the calls is %.2fx (limit 2.30)\n", r; exit (r > 2.30) }' || \
	  { echo "scale-test: FAIL (each output call with a block walked the program's calls: see program_names_read)"; exit 1; }; \
	awk -v a="$$ha" -v b="$$hb" 'BEGIN { r = b / a; \
	  printf "scale-test: boxed Hash store work at 2x the methods is %.2fx (%d, %d units; limit 2.20)\n", r, a, b; exit (r > 2.20) }' || \
	  { echo "scale-test: FAIL (a boxed Hash store rescanned unrelated method bodies)"; exit 1; }; \
	awk -v a="$$pa" -v b="$$pb" 'BEGIN { r = b / a; \
	  printf "scale-test: boxed-receiver alias work at 2x the writes is %.2fx (%d, %d units; limit 2.20)\n", r, a, b; exit (r > 2.20) }' || \
	  { echo "scale-test: FAIL (the boxed-receiver walk revisited local writes along every alias path)"; exit 1; }; \
	awk -v a="$$fa" -v b="$$fb" -v lim="$(IE_FORWARD_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: instance_eval forwarding work at 2x the wrappers is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the instance_eval forwarding walk grew superlinearly in the wrapper classes, see build_ie_map)"; exit 1; }; \
	awk -v a="$$ra" -v b="$$rb" -v lim="$(ALIAS_RECEIVERS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: alias receiver work at 2x the uses is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (an alias receiver's ask rebuilt the load record, see const_node_class_index)"; exit 1; }; \
	awk -v a="$$ta" -v b="$$tb" -v lim="$(ALIAS_RAISE_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: alias raise and rescue work at 2x the sites is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a raised or rescued alias's ask rebuilt the load record, see const_node_match_class)"; exit 1; }; \
	awk -v a="$$wa" -v b="$$wb" -v lim="$(SCALE_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: work at 4x the program is %.2fx (%d, %d units; linear 4.00, limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the front end grew superlinearly: some pass rescans per node; profile per pass, see rubys/roundhouse#72)"; exit 1; }; \
	awk -v a="$$ca" -v b="$$cb" -v lim="$(SCALE_CODEGEN_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: work at 4x the program, compiled to C, is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the C emission grew superlinearly: some pass rescans per method or call site; compare the -c and --emit-rbs counts)"; exit 1; }; \
	awk -v a="$$sa" -v b="$$sb" -v lim="$(CALL_SHAPES_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: call-shape work at 4x the units, compiled to C, is %.2fx (%d, %d units; linear 4.00, limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a binding or block-typing pass grew superlinearly: it rescans per call site or argument, see test/scale/call_shapes.sh)"; exit 1; }; \
	awk -v a="$$ka" -v b="$$kb" -v lim="$(STR_CHAIN_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: the analysis of a String chain at 4x the links is %.2fx (%d, %d units; linear 4.00, limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the analysis grew superlinearly in the length of a chain: infer_type re-inferred the chain per node, see infer_memo_boundary and SPINEL_IMEMO=shadow, #8852)"; exit 1; }; \
	awk -v a="$$ea" -v b="$$eb" -v lim="$(ENGINE_FOLDS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: engine-check folds at 2x the checks are %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (retyping nodes grew superlinearly: the kind index moved ids per retyped node, see nki_apply_moves)"; exit 1; }; \
	awk -v a="$$acca" -v b="$$accb" -v lim="$(ANSWER_CALL_CHAIN_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: the walk from a row store through 2x the methods answering calls is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the walk from a row store followed a call once per path to it: see container_call_seen)"; exit 1; }; \
	awk -v a="$$bcca" -v b="$$bccb" -v lim="$(BLOCK_CALL_CHAIN_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: a chain of block calls of names a class defines at 2x the links is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a chain of block calls read the links below each link again, see g_prmemo and a_call_lifts_block)"; exit 1; }; \
	awk -v a="$$nema" -v b="$$nemb" -v lim="$(NIL_ELEM_MARK_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: the nil-element back-mark walk through 2x the methods is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (nf_elem_mark_back revisited nodes exponentially across paths: see vo_walk_run)"; exit 1; }; \
	awk -v a="$$svca" -v b="$$svcb" -v lim="$(SEED_VALUE_CHAIN_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: the seed value-only walk through 2x the methods is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (seed_value_only revisited nodes exponentially across paths: see VoMemo)"; exit 1; }; \
	awk -v a="$$mlaa" -v b="$$mlab" -v lim="$(METHOD_LEAVES_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: whole-compile work at 2x method arms and callers is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (whole-compile work grew superlinearly, e.g. method_value_leaves rescanning per call site: see comp_method_leaves)"; exit 1; }; \
	awk -v a="$$ooa" -v b="$$oob" -v lim="$(OBJECT_OVERRIDES_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: whole-compile work at 2x Object methods and Array reopenings is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (whole-compile work grew superlinearly, e.g. the program walked per Object def and reopening: see mo_index_build)"; exit 1; }; \
	awk -v a="$$prda" -v b="$$prdb" -v lim="$(PROC_REACH_DAG_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: proc_literals_reaching through 2x the local-reassignment chain is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (proc_literals_reaching revisited locals exponentially across paths: see vo_walk_run)"; exit 1; }; \
	[ -z "$$abs" ] || \
	awk -v a="$$absa" -v b="$$absb" -v lim="$(ARR_BOX_SEED_DAG_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: the array-seed box-source walk through 2x the methods is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (arr_box_other_form revisited nodes exponentially across paths: see vo_walk_run)"; exit 1; }; \
	awk -v a="$$neda" -v b="$$nedb" -v lim="$(NULLABLE_ELEM_DAG_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: the nullable-element expression walk through 2x the methods is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (nullable_int_elem_expr revisited nodes exponentially across paths: see vo_walk_run)"; exit 1; }; \
	awk -v a="$$swda" -v b="$$swdb" -v lim="$(SRC_WALK_DAG_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: the container-source widening walk through 2x the methods is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (SrcWalk revisited nodes exponentially across paths: see VoMemo)"; exit 1; }; \
	awk -v a="$$scca" -v b="$$sccb" -v lim="$(SEND_CONTAINER_CHAIN_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: the search for a computed send name at 2x the container chains is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the search for a computed name searched a container once per path to it: see g_crh_seen)"; exit 1; }; \
	awk -v a="$$scfa" -v b="$$scfb" -v lim="$(SEND_CONTAINER_FANOUT_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: the search for a computed send name at 2x the fanned-out container chains is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the search for a computed name walked every container again for each send: see container_read_holds_computed)"; exit 1; }; \
	awk -v a="$$xa" -v b="$$xb" -v lim="$(SPLICES_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: splice work at 2x the splices is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a splice or a class_eval graft rescanned the program: see host_splice, lower_span and SceConsts)"; exit 1; }; \
	awk -v a="$$cnha" -v b="$$cnhb" -v lim="$(CONCERN_HOOKS_LIMIT)" 'BEGIN { if (a <= 0 || b <= 0) exit 1; r = b / a; \
	  printf "scale-test: Concern hook work at 2x the modules is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (an expanded hook read the program again: see desugar_class_value_class_eval, an_calls_named_first and lr_feat_name_called)"; exit 1; }; \
	awk -v a="$$civa" -v b="$$civb" -v lim="$(CLASS_IVARS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: instance variable work at 2x the classes is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a reader of an instance variable read the writes of each class: see ivar_owner_write_ids)"; exit 1; }; \
	awk -v a="$$ma" -v b="$$mb" -v lim="$(CLASS_MACROS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: class-body macro work at 2x the calls is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a class-body macro's splice rebuilt a whole-program fact: see ct_macro_form and host_splice)"; exit 1; }; \
	awk -v a="$$oa" -v b="$$ob" -v lim="$(CLASS_MACROS_ONE_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: one class of macro calls against its methods written out is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a row visited the whole class body per macro call: see lower_later and lower_span)"; exit 1; }; \
	awk -v a="$$cca" -v b="$$ccb" -v lim="$(CONST_COLLISIONS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: colliding constant work at 2x the classes is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the colliding constants' steps grew superlinearly: see prepare_class_headers, elab_prov_apply, elab_header_owner, qualify_colliding_reads and elab_const_keys)"; exit 1; }; \
	awk -v a="$$cfoa" -v b="$$cfob" -v lim="$(CONST_FALL_OUT_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: constant fall-out work at 2x the reads is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (desugar_const_fall_out rebuilt the load record for each read it rewrote)"; exit 1; }; \
	awk -v a="$$csa" -v b="$$csb" -v lim="$(CLASS_MACRO_STATE_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: class-body macro state work at 2x the calls is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a macro call followed the class's state from the body's start: see ct_class_state)"; exit 1; }; \
	awk -v a="$$cva" -v b="$$cvb" -v lim="$(CLASS_MACRO_IVARS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: class-body macro work at 2x the instance variables is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a macro call's copy of the class's state was searched for each name: see ct_ivs_copy)"; exit 1; }; \
	awk -v a="$$mla" -v b="$$mlb" -v lim="$(CLASS_MACRO_LEFT_CALLS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: class-body macro left call work at 2x the classes and calls is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a macro call walked the program for what a call left as written touches: see ct_macro_touches)"; exit 1; }; \
	awk -v a="$$dfa" -v b="$$dfb" -v lim="$(DOT_FORWARDERS_LIMIT)" 'BEGIN { \
	  if (a <= 0 || b <= 0) { print "scale-test: FAIL (no work count for test/scale/dot_forwarders.sh)"; exit 2 } \
	  r = b / a; \
	  printf "scale-test: same-name forwarder work at 2x the classes is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { [ $$? -eq 2 ] || echo "scale-test: FAIL (each forwarder read the program again for its callers: see fwd_call_counts_but)"; exit 1; }; \
	awk -v a="$$nda" -v b="$$ndb" -v lim="$(NESTED_SENDS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: nested computed send work at 2x the depth is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the arms of a send shared an argument that is a send itself: see desugar_nested_sends)"; exit 1; }; \
	awk -v a="$$qa" -v b="$$qb" -v lim="$(COND_DEFS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: open method history work at 2x the histories is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the open histories' entries or their cell writes grew superlinearly: see ver_named_one and ver_cells_write)"; exit 1; }; \
	awk -v a="$$uda" -v b="$$udb" -v lim="$(UNCALLED_DEFINER_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: method versions beside an uncalled definer at 2x the methods is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (each call of a class body asked the defs of its callees again: see lr_opaque_unread)"; exit 1; }; \
	awk -v na="$$yna" -v nb="$$ynb" -v ta="$$yta" -v tb="$$ytb" -v lim="$(CLASS_QUAL_LIMIT)" 'BEGIN { a = na - ta; b = nb - tb; \
	  r = b / (a < 1 ? 1 : a); \
	  printf "scale-test: nested class qualification work at 2x the classes is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the work of the nested classes grew superlinearly: qualify_colliding_classes asked every call about each class's native_struct declaration, see qc_native_leaf_declared)"; exit 1; }; \
	awk -v a="$$uda" -v b="$$udb" -v lim="$(SINGLETON_DEFS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: singleton def check work at 2x the defs, compiled to C, is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the arity check of a call scanned the singleton defs: see singleton_def_of)"; exit 1; }; \
	awk -v a="$$uea" -v b="$$ueb" -v lim="$(UNPLACED_DEFINERS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: unplaced definer work at 2x the bodies is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the extents of the bodies without a load point, or a run predicate over them, grew superlinearly: see lr_extents and lr_in_body)"; exit 1; }; \
	awk -v a="$$sba" -v b="$$sbb" -v lim="$(STRUCT_BLOCKS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: Struct block anonymity work at 2x the blocks is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the anonymity pass scanned the program per call of a Struct block: see block_only_declares)"; exit 1; }; \
	awk -v ma="$$mcxa" -v mb="$$mcxb" -v pa="$$mcya" -v pb="$$mcyb" -v lim="$(MM_CONVERSIONS_LIMIT)" 'BEGIN { a = mb - ma; b = pb - pa; \
	  if (a <= 0 || b <= 0) { printf "scale-test: FAIL (no growth measured for test/scale/mm_conversions.sh: %d, %d, %d, %d)\n", ma, mb, pa, pb; exit 2 } \
	  r = a / b; \
	  printf "scale-test: method_missing class work over a plain class is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { [ $$? -eq 2 ] || echo "scale-test: FAIL (a class with method_missing took more work for its conversions: see desugar_conv_method_missing)"; exit 1; }; \
	awk -v a="$$jia" -v b="$$jib" -v lim="$(MODULE_FUNCTIONS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: module function work at 2x the modules is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a module function's copy or its mapping to the def grew superlinearly: see ct_def_version and mf_copy_entries)"; exit 1; }; \
	awk -v a="$$jra" -v b="$$jrb" -v lim="$(MODULE_FUNCTIONS_LIMIT)" 'BEGIN { r = b / a; \
	  printf "scale-test: kept extend copy work at 2x the modules is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the calls that meet an extend's version were asked superlinearly: see elab_version_met)"; exit 1; }; \
	awk -v na="$$sea" -v nb="$$seb" -v ta="$$spa" -v tb="$$spb" -v lim="$(SHADOWED_EXTENDS_LIMIT)" 'BEGIN { a = na - ta; b = nb - tb; \
	  if (a <= 0 || b <= 0) { printf "scale-test: FAIL (the shadowing classes cost no more than the plain ones, %d - %d and %d - %d: the difference measures nothing; see test/scale/shadowed_extends.sh)\n", na, ta, nb, tb; exit 2 } \
	  r = b / a; \
	  printf "scale-test: shadowed extend work at 2x the classes is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { [ $$? -eq 2 ] || echo "scale-test: FAIL (each shadowing question read every call of the name: see lr_readers)"; exit 1; }; \
	awk -v na="$$ema" -v nb="$$emb" -v ta="$$epa" -v tb="$$epb" -v lim="$(EXPLICIT_MIXINS_LIMIT)" 'BEGIN { a = na - ta; b = nb - tb; \
	  if (a <= 0 || b <= 0) { printf "scale-test: FAIL (the mixed-in classes cost no more than the plain ones, %d - %d and %d - %d: the difference measures nothing; see test/scale/explicit_mixins.sh)\n", na, ta, nb, tb; exit 2 } \
	  r = b / a; \
	  printf "scale-test: explicit mixin work at 2x the classes is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { [ $$? -eq 2 ] || echo "scale-test: FAIL (the mixins grew superlinearly: a walk of the program per mixin statement, see erm_declared_as, or the load record's cells rewritten per copy, see elab_hold)"; exit 1; }; \
	awk -v na="$$ica" -v nb="$$icb" -v ta="$$ipa" -v tb="$$ipb" -v lim="$(INCLUDE_COPIES_LIMIT)" 'BEGIN { a = na - ta; b = nb - tb; \
	  if (a <= 0 || b <= 0) { printf "scale-test: FAIL (the including classes cost no more than the plain ones, %d - %d and %d - %d: the difference measures nothing; see test/scale/include_copies.sh)\n", na, ta, nb, tb; exit 2 } \
	  r = b / a; \
	  printf "scale-test: include copy work at 2x the classes is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { [ $$? -eq 2 ] || echo "scale-test: FAIL (the rebound marks walked every call of the program once per method an include copies: see ie_rb_scan)"; exit 1; }; \
	awk -v na="$$dta" -v nb="$$dtb" -v ta="$$dpa" -v tb="$$dpb" -v lim="$(DISPATCH_TABLE_LOCAL_LIMIT)" 'BEGIN { \
	  if (na == "" || nb == "" || ta <= 0 || tb <= 0) { print "scale-test: FAIL (no work measured for test/scale/dispatch_table_local.sh)"; exit 2 } \
	  r = (nb / tb) / (na / ta); \
	  printf "scale-test: dispatch-table local overhead at 2x the stores grows %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { [ $$? -eq 2 ] || echo "scale-test: FAIL (each store of a local into a dispatch table walked the local's every write: see table_local_int_returning)"; exit 1; }; \
	awk -v a="$$oma" -v b="$$omb" -v lim="$(OWN_METHOD_WRITES_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: own-method write work at 2x the writes is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (each write of a local from a method of the program walked every call for what may define the name: see nb_name_def_only)"; exit 1; }; \
	awk -v na="$$bca" -v nb="$$bcb" -v ta="$$bpa" -v tb="$$bpb" -v lim="$(BLOCK_CONDITIONS_LIMIT)" 'BEGIN { a = na - ta; b = nb - tb; \
	  if (a <= 0 || b <= 0) { printf "scale-test: FAIL (the block conditions cost no more than the plain ones, %d - %d and %d - %d: the difference measures nothing; see test/scale/block_conditions.sh)\n", na, ta, nb, tb; exit 2 } \
	  r = b / a; \
	  printf "scale-test: block condition work at 2x the methods is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { [ $$? -eq 2 ] || echo "scale-test: FAIL (the block_given? rewrite walked the whole table for each method's block parameter: see an_phase_class_structure)"; exit 1; }; \
	awk -v a="$$tla" -v b="$$tlb" -v lim="$(TABLE_LOOP_CONSTS_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: table loop constant work at 2x the classes is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (each loop over a constant table walked the whole program for the constant: see dmu_name_clear)"; exit 1; }; \
	awk -v a="$$ysa" -v b="$$ysb" -v lim="$(YIELD_SUPER_CALLS_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: yielding methods reached by super at 2x the classes is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (each yielding method walked the calls of its name or the supers: see pf_calls_want and yvt_sup_index)"; exit 1; }; \
	awk -v a="$$qta" -v b="$$qtb" -v lim="$(COND_DEFS_CPU_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: open method history work at 4x the histories is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the open histories' asks or makes did work the count does not see once per history, such as a whole-program map: see ver_entries_build)"; exit 1; }; \
	awk -v a="$$fla" -v b="$$flb" -v lim="$(FACE_LANDINGS_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: visibility face work at 2x the landing classes is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (each class a call may land on asked lookups that answer the same for every class: see ct_face_for)"; exit 1; }; \
	awk -v a="$$iha" -v b="$$ihb" -v lim="$(INHERITED_CLASS_CALLS_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: inherited class method lookup work at 4x the classes is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (each class-body call scanned every scope per ancestor for its name: see smx_scan)"; exit 1; }; \
	awk -v a="$$rsna" -v b="$$rsnb" -v lim="$(RESCUE_SHARED_NAME_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: rescue binding work at 4x the arms of one name is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (each rescue arm asked again what its name's arms share, or walked every begin for its own: see type_rescue_bindings)"; exit 1; }; \
	awk -v a="$$mma" -v b="$$mmb" -v lim="$(MISSING_METHOD_SITES_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: missing-method split work at 2x the call sites is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (desugar_missing_method_calls's counted work grew faster than its call sites, as where an undef ask rebuilt the map per site outside the plan frame: see cplan_undef_at and cplan_undef_before)"; exit 1; }; \
	awk -v a="$$lka" -v b="$$lkb" -v lim="$(LONG_CHAIN_ASKS_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: lookups along a long chain at 2x the sites is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a lookup along a chain asked every entry or mixin for a name it does not hold: see lr_chain_holders and lr_mixins_plain)"; exit 1; }; \
	awk -v a="$$drga" -v b="$$drgb" -v lim="$(DESUGAR_REGISTER_REOPENS_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: desugar and register work at 2x the reopenings of a builtin is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a pass over a builtin's reopenings walked the table or every reopening once per reopening: see mo_def_is_toplevel, engine_lexically_nested and desugar_builtin_reopen_self_calls_at)"; exit 1; }; \
	awk -v a="$$rta" -v b="$$rtb" -v lim="$(REFL_METHOD_TABLE_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: method_defined? table work at 2x the classes is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (emit_refl_method_defined asked every class for every name of the table: see md_chain_class)"; exit 1; }; \
	awk -v a="$$cgo" -v b="$$cgk" -v lim="$(CONST_GET_CLASSES_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: computed const_get work on N classes is %.2fx that on one class (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (computed const_get calls on classes without constants had arms of their own: see cg_plain)"; exit 1; }; \
	awk -v a="$$maa" -v b="$$mab" -v lim="$(MUTATOR_ARG_METHODS_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: mutator receiver rebind work at 2x the classes of one body is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (desugar_mutator_recv_rebind asked every method of a name again at each call of the name: see mrr_callee_assigns)"; exit 1; }; \
	awk -v a="$$bea" -v b="$$beb" -v lim="$(BOXED_CLASS_ENUM_CALLS_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: boxed Enumerable call split work at 2x the classes and call sites is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (desugar_builtin_enum_calls asked whether a boxed receiver holds a Class value between its rewrites, each ask building the receiver walk's indexes again, or asked every class for an arm at each call: see poly_recv_cmethod_answers and enum_arm_classes)"; exit 1; }; \
	awk -v a="$$wnha" -v b="$$wnhb" -v lim="$(WIDEN_NULLABLE_HASHES_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: nullable Hash widening work at 2x the methods is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (widen_nullable_keyed_hash_literals rescanned the program per Hash site: see WnhSlots)"; exit 1; }; \
	awk -v a="$$shla" -v b="$$shlb" -v lim="$(STRING_SHL_STORAGE_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: frozen-string << check work at 2x the methods is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (an_phase_storage scanned the whole table per << call: see warn_frozen_string_shl)"; exit 1; }; \
	awk -v a="$$rwa" -v b="$$rwb" -v lim="$(RECONCILE_WIDENING_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: reconcile-check widening work at 2x the classes is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (an_phase_reconcile_check rescanned all CallNodes per widened scope)"; exit 1; }; \
	awk -v a="$$clba" -v b="$$clbb" -v lim="$(CONTAINER_LITERAL_BINDS_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: container-literal work at 2x the parameter bindings is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the container literals a binding asks were walked again after each parameter type set, see container_kept)"; exit 1; }; \
	awk -v a="$$tca" -v b="$$tcb" 'BEGIN { if (a <= 0) exit 1; r = b / a; \
	  printf "scale-test: type clone work at 2x the methods is %.2fx (limit 2.30)\n", r; exit (r > 2.30) }' || \
	  { echo "scale-test: FAIL (make_type_clones scanned unrelated calls per method)"; exit 1; }; \
	awk -v a="$$eaga" -v b="$$eagb" -v lim="$(ENGINE_ABSENT_GUARDS_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: engine-absent guard work at 2x the guards is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (desugar_engine_branches rescanned the table per guard: see EngineAbsIx)"; exit 1; }; \
	awk -v a="$$hcaa" -v b="$$hcab" -v lim="$(HELD_CODE_ASKS_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: held-code ask work at 2x the methods is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the load record walked the program's stored code, or asked what the runtime calls back, again for each body a def ask reads: see lr_asked_drop)"; exit 1; }; \
	awk -v a="$$ccea" -v b="$$cceb" -v lim="$(CLASS_VALUE_CLASS_EVALS_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: class_eval on a class value work at 2x the methods is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (program_defines_name scanned every node for each class_eval on a class value)"; exit 1; }; \
	awk -v a="$$unsa" -v b="$$unsb" -v lim="$(UNREAD_NAME_SITES_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: unread-returns work at 2x the methods of a name and its reading calls is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (cplan_value_may_reach scanned every class for a method's class family per reading call)"; exit 1; }; \
	awk -v a="$$mdra" -v b="$$mdrb" -v lim="$(METHOD_DEFINED_READERS_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: method_defined? survey work at 2x the classes is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the presence survey walked every class for each method_defined? of a class value and each name: see ver_next_class)"; exit 1; }; \
	awk -v a="$$cmda" -v b="$$cmdb" -v lim="$(CLASS_METHOD_DEFINED_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: work at 2x the classes that ask their own method_defined? of a run-time name is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (each class asked each versioned name of the program: see ver_names_of_class)"; exit 1; }; \
	awk -v a="$$cdma" -v b="$$cdmb" -v lim="$(COMPUTED_DEFINER_MACROS_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: computed definer macro work at 2x the macros is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (the scope walk scanned the program again for each define_method of a computed name it made a NameError: see umk_edit_begin)"; exit 1; }; \
	awk -v a="$$dpna" -v b="$$dpnb" -v lim="$(DEFINER_PARAM_NAMES_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: definer parameter name work at 2x the classes is %.2fx (limit %.2f)\n", r, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (each definer named by a parameter walked the whole program: see ct_names_build)"; exit 1; }; \
	awk -v a="$$bnva" -v b="$$bnvb" -v lim="$(BARE_NEW_VERSIONS_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: bare-new version work at 2x the classes is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a call on a bare new in a class method was asked of each class that defines its name: see ct_self_new_class)"; exit 1; }; \
	awk -v a="$$nonma" -v b="$$nonmb" -v lim="$(NILABLE_OBJECT_NIL_METHODS_LIMIT)" 'BEGIN { if (a <= 0) exit 1; r = b / a; \
	  printf "scale-test: nilable-object nil-method work at 2x the classes is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (desugar_nilable_object_nil_methods rescanned all AST nodes or local/ivar/new writes per candidate)"; exit 1; }; \
	awk -v a="$$ewca" -v b="$$ewcb" -v lim="$(ENUM_WALK_CALLS_LIMIT)" 'BEGIN { if (a <= 0) exit 1; r = b / a; \
	  printf "scale-test: enum-walk desugar work at 4x unrelated calls is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (desugar_enum_walk_calls rescanned all CallNodes per fixpoint round)"; exit 1; }; \
	awk -v a="$$plla" -v b="$$pllb" -v lim="$(PRINT_LAST_LINE_LIMIT)" 'BEGIN { if (a <= 0) exit 1; r = b / a; \
	  printf "scale-test: print-last-line desugar work at 4x unrelated calls is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (desugar_print_last_line rescanned the AST in program_may_define_print per round)"; exit 1; }; \
	awk -v a="$$arna" -v b="$$arnb" -v c="$$arra" -v d="$$arrb" -v lim="$(ALIAS_RUNTIME_NAMES_LIMIT)" 'BEGIN { if (a <= 0 || c <= 0) exit 1; r = b / a; s = d / c; \
	  printf "scale-test: run-time alias_method work at 2x the defs is %.2fx without one, %.2fx with one (limit %.2f)\n", r, s, lim; exit (r > lim || s > lim) }' || \
	  { echo "scale-test: FAIL (desugar_alias_runtime_names gathered names without a run-time alias_method, or searched them in a list)"; exit 1; }; \
	awk -v a="$$scpa" -v b="$$scpb" -v lim="$(SLICE_CALLABLE_PATTERN_LIMIT)" 'BEGIN { if (a <= 0) exit 1; r = b / a; \
	  printf "scale-test: slice-callable-pattern desugar work at 4x unrelated calls is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (desugar_slice_callable_pattern scanned all CallNodes per fixpoint round)"; exit 1; }; \
	awk -v a="$$eawa" -v b="$$eawb" -v lim="$(EXC_ATTR_WRITERS_LIMIT)" 'BEGIN { if (a <= 0) exit 1; r = b / a; \
	  printf "scale-test: rescued-value attribute write work at 2x the exception classes is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a write on a rescued value asked each exception class for its writer again, see exc_writer_classes)"; exit 1; }; \
	awk -v a="$$epra" -v b="$$eprb" -v lim="$(EXC_PRIVATE_RESPONDS_LIMIT)" 'BEGIN { if (a <= 0) exit 1; r = b / a; \
	  printf "scale-test: rescued-value respond_to? work at 2x the classes that make the method private is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a respond_to? on a rescued value asked each exception class and class body again, see cplan_exc_respond)"; exit 1; }; \
	awk -v a="$$ecra" -v b="$$ecrb" -v lim="$(EXTENDED_CLASS_RESPONDS_LIMIT)" 'BEGIN { if (a <= 0) exit 1; r = b / a; \
	  printf "scale-test: run-time respond_to? work at 2x the classes beside an extended one is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (an extend anywhere had every class asked for the versions of every name on its class side, see ver_cside_steps)"; exit 1; }; \
	awk -v a="$$cpra" -v b="$$cprb" -v lim="$(CONST_PATH_READS_LIMIT)" 'BEGIN { if (a <= 0) exit 1; r = b / a; \
	  printf "scale-test: constant path reads at 2x the classes and paths are %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (each constant path counted every class's name before its root was asked, see dyn_path_value_root)"; exit 1; }; \
	awk -v a="$$cya" -v b="$$cyb" -v lim="$(CMETHOD_CYCLES_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: receiving-class work at 2x a cycle of bare class-method calls is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a class method in a cycle of bare calls was worked out again on each path into it: see cm_self_cls_visit)"; exit 1; }; \
	awk -v a="$$bfa" -v b="$$bfb" -v lim="$(BLOCK_FORWARD_CYCLES_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: block-value work at 2x a cycle of each methods handing their block on is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a method whose block-value answer rested on a cycle was searched again on each path into it: see cplan_block_value_ignored)"; exit 1; }; \
	awk -v a="$$mca" -v b="$$mcb" -v lim="$(MERGE_ANSWER_CYCLES_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: boxed-Array source work at 2x a cycle of merge methods answering each other is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a boxed-Array source walk kept no record for a visit that came back to one still running and walked the cycle again on each path into it: see widen_boxed_array_sources)"; exit 1; }; \
	awk -v a="$$baa" -v b="$$bab" -v lim="$(BOXED_CLASS_AREF_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: boxed [] emission work at 2x the methods is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a boxed [] re-entry made the next boxed call walk the whole table: see program_has_basic_object and pivs_local_escapes)"; exit 1; }; \
	awk -v a="$$bsa" -v b="$$bsb" -v lim="$(BOXED_AREF_SELF_CALLS_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: boxed [] beside a dispatch on self at 2x the methods is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a call renamed by a boxed [] re-entry made the dispatch on self walk every method body: see self_only_facts)"; exit 1; }; \
	[ -z "$$ffi" ] || \
	awk -v na="$$lca" -v nb="$$lcb" -v ta="$$lpa" -v tb="$$lpb" -v lim="$(FFI_LIBRARY_CALLS_LIMIT)" 'BEGIN { a = na - ta; b = nb - tb; \
	  if (a <= 0 || b <= 0) { printf "scale-test: FAIL (the FFI programs cost no more than the plain ones, %d - %d and %d - %d: the difference measures nothing; see test/scale/ffi_library_calls.sh)\n", na, ta, nb, tb; exit 2 } \
	  r = b / a; \
	  printf "scale-test: FFI library module work at 2x the classes is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { [ $$? -eq 2 ] || echo "scale-test: FAIL (each question whether a name is an FFI library module walked the whole table: see ffi_library_module)"; exit 1; }; \
	[ -z "$$ffi" ] || \
	awk -v a="$$lda" -v b="$$ldb" -v lim="$(FFI_DYNAMIC_CALLS_LIMIT)" 'BEGIN { if (a <= 0) a = 1; r = b / a; \
	  printf "scale-test: dynamic FFI call work at 2x the calls is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim; exit (r > lim) }' || \
	  { echo "scale-test: FAIL (a question whether a class is an FFI library module, asked after each rewrite, walked the table again: see rewrite_ffi_dynamic_calls)"; exit 1; }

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
gate-props: run-scale-test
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
	@ok=1; \
	if ! command -v ruby >/dev/null 2>&1; then echo "diff-test: skipped (needs ruby)"; exit 0; fi; \
	TMPDIR=$$(mktemp -d "$${TMPDIR:-/tmp}/spinel-difftest.XXXXXX") || exit 1; export TMPDIR; \
	mkdir -p "$$TMPDIR/work dir/bin" && ln -s "work dir/bin" "$$TMPDIR/link" || exit 1; \
	src="$$TMPDIR/work dir/it's here.rb"; \
	printf 'puts ENV["SPINEL_DIFF_REF"] || RUBY_ENGINE\n' > "$$src" || exit 1; \
	printf '#!/bin/sh\nexport SPINEL_DIFF_REF=custom-ruby\nexec ruby "$$@"\n' > "$$TMPDIR/work dir/ref ruby" || exit 1; \
	chmod +x "$$TMPDIR/work dir/ref ruby" || exit 1; \
	out=$$(cd "$$TMPDIR" && TMPDIR="$$TMPDIR/work dir" "$(abspath $(SPINEL))" diff "$$src" --ruby "link/../ref ruby"); rc=$$?; \
	[ $$rc -eq 1 ] && echo "$$out" | grep -q '^-custom-ruby$$' && echo "$$out" | grep -q '^+spinel$$' || \
	  { echo "diff-test: FAIL (paths with spaces and an apostrophe: rc=$$rc)"; echo "$$out"; ok=0; }; \
	out=$$($(SPINEL) diff test/fixtures/diff/same.rb); rc=$$?; \
	[ $$rc -eq 0 ] && echo "$$out" | grep -q '^spinel diff: same$$' || { echo "diff-test: FAIL (same.rb: rc=$$rc)"; echo "$$out"; ok=0; }; \
	out=$$($(SPINEL) diff test/fixtures/diff/frozen_literal.rb); rc=$$?; \
	[ $$rc -eq 1 ] && echo "$$out" | grep -q '^spinel diff: exception-diff$$' && echo "$$out" | grep -q 'FrozenError' || { echo "diff-test: FAIL (frozen_literal.rb: rc=$$rc)"; echo "$$out"; ok=0; }; \
	out=$$($(SPINEL) diff test/fixtures/diff/refused.rb); rc=$$?; \
	[ $$rc -eq 2 ] && echo "$$out" | grep -q '^spinel diff: compile-error$$' || { echo "diff-test: FAIL (refused.rb: rc=$$rc)"; echo "$$out"; ok=0; }; \
	out=$$($(SPINEL) diff test/fixtures/diff/confirmation.rb -- crash); rc=$$?; \
	[ $$rc -eq 3 ] && echo "$$out" | grep -q '^spinel diff: crash$$' && echo "$$out" | grep -q 'second run).*SIGKILL' || { echo "diff-test: FAIL (confirmation crash: rc=$$rc)"; echo "$$out"; ok=0; }; \
	out=$$($(SPINEL) diff test/fixtures/diff/confirmation.rb --timeout 15 -- timeout); rc=$$?; \
	[ $$rc -eq 1 ] && echo "$$out" | grep -q '^spinel diff: timeout$$' && echo "$$out" | grep -q 'second run).*timed out' || { echo "diff-test: FAIL (confirmation timeout: rc=$$rc)"; echo "$$out"; ok=0; }; \
	$(SPINEL) diff --emit-issue "$${TMPDIR:-/tmp}/spinel-diff-test.md" test/fixtures/diff/frozen_literal.rb >/dev/null; \
	grep -q '^spinel diff: exception-diff$$' "$${TMPDIR:-/tmp}/spinel-diff-test.md" || { echo "diff-test: FAIL (--emit-issue wrote no report)"; ok=0; }; \
	rm -f "$${TMPDIR:-/tmp}/spinel-diff-test.md"; \
	ls "$$TMPDIR"/spinel-diff-* >/dev/null 2>&1 && { echo "diff-test: FAIL (scratch files left behind)"; ok=0; }; \
	out=$$($(SPINEL) diff test/fixtures/diff/same.rb --keep-tmp) || ok=0; \
	kept=$$(printf '%s\n' "$$out" | sed -n 's/^  scratch kept under //p'); \
	$(SPINEL) diff test/fixtures/diff/same.rb >/dev/null && [ -n "$$kept" ] && [ -s "$$kept/same.rb.ref.out" ] || \
	  { echo "diff-test: FAIL (second run lost the kept output)"; ok=0; }; \
	$(SPINEL) diff /nonexistent.rb >/dev/null 2>&1; [ $$? -eq 4 ] || { echo "diff-test: FAIL (a missing file is the tool's own error, exit 4)"; ok=0; }; \
	rm -rf "$$TMPDIR"; \
	[ $$ok -eq 1 ] && echo "diff-test: pass" || exit 1
# `spinel run` and `spinel irb` start the interpreter beside the compiler
# (src/main.c, exec_interpreter). The gate does not build the interpreter,
# so a copy of the compiler in a directory of its own gets a script in the
# place of the interpreter: the script gets the arguments untouched, and
# its status is the answer. With nothing in that place, one line names
# `make fluxpinel` and the status is 4.
.PHONY: run-test
run-test: $(SPINEL)
	@D=$$(mktemp -d "$${TMPDIR:-/tmp}/spinel-runtest.XXXXXX"); ok=1; \
	fail() { echo "run-test: FAIL ($$1: rc=$$rc)"; echo "$$out"; ok=0; }; \
	cp $(SPINEL) $$D/spinel; \
	for c in run irb; do \
	  out=$$($$D/spinel $$c build a 2>&1); rc=$$?; \
	  [ $$rc -eq 4 ] && echo "$$out" | grep -q 'build it with `make fluxpinel`' || fail "$$c with no interpreter"; \
	done; \
	printf '#!/bin/sh\necho "args: $$*"\nexit 7\n' > $$D/fluxpinel; chmod +x $$D/fluxpinel; \
	for c in run irb; do \
	  out=$$($$D/spinel $$c build -e 'p 1' -- x 2>&1); rc=$$?; \
	  [ $$rc -eq 7 ] && [ "$$out" = "args: build -e p 1 -- x" ] || fail "$$c with the arguments and the status"; \
	done; \
	rm -rf "$$D"; \
	[ $$ok -eq 1 ] && echo "run-test: pass" || exit 1
gate-bench: bench
gate-optcarrot: optcarrot
gate-rubyboy: rubyboy
.PHONY: gate-compile-time
gate-compile-time: compile-time-test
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

# ---- Install ----

PREFIX   ?= /usr/local
SPNLDIR   = $(PREFIX)/lib/spinel

# Install the compiler, the spin project tool, and the runtime.
install: all bin/spin noexc-runtimes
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
	install -m 644 lib/sp_bigint_none.o $(SPNLDIR)/lib/
	install -m 644 $(SP_TEXT_MARK_OBJS) $(SPNLDIR)/lib/
	install -m 644 lib/libspinel_rt_mt.a $(SPNLDIR)/lib/
	install -m 644 lib/libspinel_rt_nogc.a lib/libspinel_rt_mt_nogc.a $(SPNLDIR)/lib/
	install -m 644 $(SP_RT_NOEXC_LIB) $(SP_RT_NOEXC_REPORT_LIB) $(SPNLDIR)/lib/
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
	install -d $(SPNLDIR)/lib/newlib/sys $(SPNLDIR)/lib/newlib/arpa $(SPNLDIR)/lib/newlib/netinet
	for f in lib/newlib/*.h lib/newlib/sp_newlib.c; do install -m 644 $$f $(SPNLDIR)/lib/newlib/; done
	for d in sys arpa netinet; do for h in lib/newlib/$$d/*.h; do install -m 644 $$h $(SPNLDIR)/lib/newlib/$$d/; done; done
	$(PLATFORM_INSTALL)
	@for a in $(SP_RT_WASI_LIB) $(SP_RT_WASI_NOEXC_LIB) $(SP_RT_WASI_NOEXC_REPORT_LIB); do \
	  if [ -f $$a ]; then \
	    install -d $(SPNLDIR)/lib/wasm32-wasi; \
	    install -m 644 $$a $(SPNLDIR)/lib/wasm32-wasi/; \
	  fi; \
	done
	@for a in $(SP_RT_EM_LIB) $(SP_RT_EM_NOEXC_LIB) $(SP_RT_EM_NOEXC_REPORT_LIB) $(SP_RT_EM_NOGC_LIB) $(SP_RT_EM_NOEXC_NOGC_LIB); do \
	  if [ -f $$a ]; then \
	    install -d $(SPNLDIR)/lib/wasm32-emscripten; \
	    install -m 644 $$a $(SPNLDIR)/lib/wasm32-emscripten/; \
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
	@# no precompiled header in an installation (it would take 30 to 150 MB
	@# there): an installed spinel compiles spinel_rt.h as text. One that an
	@# earlier install left goes.
	@rm -rf $(SPNLDIR)/lib/pch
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

# Its output is checked against CRuby's, so it needs a Ruby 4.0 (GATE_RUBY or
# PATH) and is skipped without one.
.PHONY: cext-compiler-test
cext-compiler-test: $(SPINEL) lib/libspinel_rt.a lib/libspinel_cext_rt.a
	@r=$$(sh tools/gate-ruby) || { echo "cext-compiler-test: skipped (no Ruby 4.0 or later; set GATE_RUBY)"; exit 0; }; \
	RH=$$("$$r" -rrbconfig -e 'print RbConfig::CONFIG["rubyhdrdir"]'); \
	if [ ! -f "$$RH/ruby.h" ]; then echo "cext-compiler-test: skipped (no ruby.h)"; exit 0; fi; \
	CC="$(CC)" "$$r" test/cext/compiler-test.rb && CC="$(CC)" "$$r" test/cext/send-test.rb && CC="$(CC)" "$$r" test/cext/api-test.rb

# Threaded extensions are an opt-in runtime; ordinary MT objects stay unchanged.
build/cext-mt/%.o: lib/%.c $(RT_HDRS) lib/sp_cext.h include/ruby.h include/ruby/thread.h
	@mkdir -p $(@D)
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(MT_DEF) -DSP_CEXT -Iinclude -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@

CEXT_MT_MEMBERS = $(RT_MEMBERS) sp_cext sp_cext_exc sp_cext_bridge sp_cext_thread
lib/libspinel_cext_rt_mt.a: $(RE_MT_OBJ) $(addprefix build/cext-mt/,$(addsuffix .o,$(CEXT_MT_MEMBERS))) $(PLATFORM_MT_OBJ)
	$(AR_DET) ar rcs $@ $^

# The lock test needs only a C compiler; threads-test.rb checks against CRuby,
# so it needs a Ruby 4.0 (GATE_RUBY or PATH) and is skipped without one.
.PHONY: cext-threads-test
cext-threads-test: $(SPINEL) lib/libspinel_cext_rt.a lib/libspinel_cext_rt_mt.a
	$(CC) -O2 -DSP_CEXT -DSP_THREADS -Iinclude -Ilib test/cext/threads/lock.c lib/sp_cext_thread.c -pthread -o build/cext/cxl-lock-test
	./build/cext/cxl-lock-test
	@r=$$(sh tools/gate-ruby) || { echo "cext-threads-test: skipped (no Ruby 4.0 or later; set GATE_RUBY)"; exit 0; }; \
	RH=$$("$$r" -rrbconfig -e 'print RbConfig::CONFIG["rubyhdrdir"]'); \
	if [ ! -f "$$RH/ruby.h" ]; then echo "cext-threads-test: skipped (no ruby.h)"; exit 0; fi; \
	CC="$(CC)" "$$r" test/cext/threads-test.rb

bin/spinel-cext-build: tools/cext-record.rb tools/cext-extconf.rb tools/spin/toml.rb tools/cext/recorder.c tools/cext/recorder.h include/ruby.h lib/libspinel_cext_rt.a lib/libspinel_cext_rt_mt.a
