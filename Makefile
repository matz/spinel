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

.PHONY: gap-check arch-kpi-check arch-kpi-report route-audit entry-names-check node-fields-check ty-setter-check imemo-shadow-test imemo-shadow-corpus int-min-test all hooks share-strings-test line-map-check unit-stability-test incremental-test incremental-bench gate-tool-test regexp wasm-rt wasm-test emscripten-rt emscripten-test rbs_extract rbs-test rbs-seed-test inline-rbs-test rbs-seed-extractor cident plan-check-test method-table-check timing-test shadow-check signal-default-test source-marker-test magic-comment-test repr-check-test run-scale-test gate-costs arm-check-test traits-check-test poly-cold-test bop-arity-check-test bop-features-check-test bop-callbacks-test bop-share-check-test share-spec-check bop-callbacks-check arity-spec-check runtime-gvar-check builtin-method-tables-check builtin-method-tables-regen value-edges-check value-edges-regen implied-calls-check implied-calls-regen implied-calls-test lower-rows-check node-kinds-check node-kinds-regen package-facts-check package-facts-regen boot-tables-check boot-tables-regen value-pos-test value-origin-test re-lit-test reject-test cli-opts-test link-names-test reach-test defer-refusals-test check-stores-test backtrace-test gc-minor-test thread-puts-test ext-test ext-cruby-test alloc-report-test no-bigint-test no-alloc-report-test rubyspec rubyspec-gate spin-check \ repr-diff c-costs alloc-diff \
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
# (three recipes: one shell command holds at most 128KB, and the checks outgrew it)
.PHONY: infer-test-1 infer-test-2 infer-test-3
infer-test: infer-test-1 infer-test-2 infer-test-3
infer-test-1: $(SPINEL) $(SP_RT_LIB)
	@tmp=$$(mktemp -d /tmp/spinel-infer.XXXXXX); ok=1; \
	for f in test/infer/*.rb; do \
	  $(SPINEL) "$$f" -o "$$tmp/ibin" >/dev/null 2>&1 || { echo "infer-test: FAIL ($$f: the emitted C does not compile)"; ok=0; continue; }; \
	  "$$tmp/ibin" >/dev/null 2>&1 || { echo "infer-test: FAIL ($$f: the program does not run)"; ok=0; }; \
	done; \
	$(SPINEL) test/infer/nil_fact_detached_read.rb --emit-types -o "$$tmp/nfdr.json" >/dev/null 2>&1; \
	grep -q '"line":10,"col":8,[^}]*"name":"n",[^}]*"nullable":false' "$$tmp/nfdr.json" || { echo "infer-test: FAIL (a read of a local in arguments a lowering left outside the tree made the local nil: the definite-assignment walk found no statement around it)"; ok=0; }; \
	if [ -f "$(RBS_INC)/rbs/parser.h" ]; then \
	$(SPINEL) test/getter_pending_receiver.rb -c --no-line-map -o "$$tmp/gpr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (getter_pending_receiver: -c)"; ok=0; }; \
	for cls in Response Entry; do \
	  awk "/^struct sp_$${cls}_s \\{/,/^\\}/" "$$tmp/gpr.c" | grep -Fq 'sp_StrStrHash * iv_headers;' || { echo "infer-test: FAIL (a pending getter receiver widened $$cls headers)"; ok=0; }; \
	done; \
	else echo "infer-test: getter_pending_receiver skipped (no rbs parser)"; fi; \
	$(SPINEL) test/proc_form_unrun_block_param_read_in_place.rb -c --no-line-map -o "$$tmp/pfu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (proc_form_unrun_block_param_read_in_place: -c)"; ok=0; }; \
	! grep -q '_pf(' "$$tmp/pfu.c" || { echo "infer-test: FAIL (a yielding method whose &blk only a block run in place reads got a proc form no call runs, its parameters boxed)"; ok=0; }; \
	$(SPINEL) test/getter_pending_receiver_fallback.rb -c --no-line-map -o "$$tmp/gpf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (getter_pending_receiver_fallback: -c)"; ok=0; }; \
	awk '/^struct sp_Ring_s \{/,/^\}/' "$$tmp/gpf.c" | grep -Fq 'sp_PolyPolyHash * iv_data;' || { echo "infer-test: FAIL (an unknown getter receiver lost its conservative write)"; ok=0; }; \
	$(SPINEL) test/getter_boxed_receiver_owners.rb -c --no-line-map -o "$$tmp/gbo.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (getter_boxed_receiver_owners: -c)"; ok=0; }; \
	awk '/^struct sp_Left_s \{/,/^\}/' "$$tmp/gbo.c" | grep -Fq 'sp_PolyPolyHash * iv_letters;' && awk '/^struct sp_Right_s \{/,/^\}/' "$$tmp/gbo.c" | grep -Fq 'sp_PolyPolyHash * iv_numbers;' || { echo "infer-test: FAIL (a boxed getter receiver lost a possible owner)"; ok=0; }; \
	$(SPINEL) test/array_filled_by_callee_shapes.rb -c --no-line-map -o "$$tmp/afs.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_filled_by_callee_shapes: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_Bag_s \{/,/^\}/' "$$tmp/afs.c" | grep -c 'sp_IntArray \* iv_[a-g];')" = 7 ] || { echo "infer-test: FAIL (an empty [] a helper only pushes into lost the helper's element kind)"; ok=0; }; \
	SPINEL_CLS_FACTS=1 $(SPINEL) test/infer/open_receiver_beside_plain_self.rb -c -o "$$tmp/orp.c" 2> "$$tmp/orp.txt" >/dev/null || { echo "infer-test: FAIL (open_receiver_beside_plain_self: -c)"; ok=0; }; \
	grep -Eq "_self.rb:34 eat receiver: Apple( [+]|$$)" "$$tmp/orp.txt" && grep -Eq "_self.rb:35 eat receiver: Pear( [+]|$$)" "$$tmp/orp.txt" || { echo "infer-test: FAIL (a dup or a << on a value of any class joined the elements of every such receiver through a self that holds none)"; ok=0; }; \
	$(SPINEL) test/obj_array_reduce_narrows.rb -c --no-line-map -o "$$tmp/oar.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile obj_array_reduce_narrows)"; exit 1; }; \
	awk '/^struct sp_Bin_s \{/,/^\}/' "$$tmp/oar.c" | grep -Fq 'sp_PtrArray * iv_cells;' || { echo "infer-test: FAIL (a reduce or an inject over an Array of one class kept it boxed)"; ok=0; }; \
	$(SPINEL) test/dynamic_new_unreached_initialize.rb -c --no-line-map -o "$$tmp/dnu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (dynamic_new_unreached_initialize: -c)"; ok=0; }; \
	awk '/^struct sp_Holder_s \{/,/^\}/' "$$tmp/dnu.c" | grep -Fq 'sp_Base * iv_model;' || { echo "infer-test: FAIL (a new on an unpinned receiver bound the initialize of a class it cannot reach)"; ok=0; }; \
	$(SPINEL) test/dynamic_new_unreached_initialize_any.rb -c --no-line-map -o "$$tmp/dna.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (dynamic_new_unreached_initialize_any: -c)"; ok=0; }; \
	awk '/^struct sp_Holder_s \{/,/^\}/' "$$tmp/dna.c" | grep -Fq 'sp_Base * iv_model;' || { echo "infer-test: FAIL (a new on a receiver the walk knows nothing of bound the initialize of a class it cannot reach)"; ok=0; }; \
	$(SPINEL) test/never_returning_receiver_typed_store.rb -c --no-line-map -o "$$tmp/nrts.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (never_returning_receiver_typed_store: -c)"; ok=0; }; \
	awk '/^struct sp_Helper_s \{/,/^\}/' "$$tmp/nrts.c" | grep -Fq 'sp_SymPolyHash * iv_options;' || { echo "infer-test: FAIL (a call no method answers boxed the ivar its method reads)"; ok=0; }; \
	[ "$$(awk '/^struct sp_Helper_s \{/,/^\}/' "$$tmp/nrts.c" | grep -cE '^  (sp_StrArray \* iv_names|sp_String \* iv_label);')" = 2 ] || { echo "infer-test: FAIL (the value of a call no method answers boxed @names or @label, the slots it is stored into)"; ok=0; }; \
	$(SPINEL) test/builtin_part_unknown_method.rb -c --no-line-map -o "$$tmp/bpu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (builtin_part_unknown_method: -c)"; ok=0; }; \
	awk '/^struct sp_Report_s \{/,/^\}/' "$$tmp/bpu.c" | grep -Fq 'sp_int iv_depth;' || { echo "infer-test: FAIL (a call no builtin value answers loaded the contents of the receiver through its builtin part)"; ok=0; }; \
	$(SPINEL) test/builtin_part_unknown_method_files.rb -c --no-line-map -o "$$tmp/bpf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (builtin_part_unknown_method_files: -c)"; ok=0; }; \
	awk '/^struct sp_Report_s \{/,/^\}/' "$$tmp/bpf.c" | grep -Fq 'sp_int iv_depth;' || { echo "infer-test: FAIL (a library a program requires, or a module method of the name, made a call no builtin value answers one it may)"; ok=0; }; \
	$(SPINEL) test/builtin_part_own_load.rb -c --no-line-map -o "$$tmp/bpl.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (builtin_part_own_load: -c)"; ok=0; }; \
	awk '/^struct sp_Report_s \{/,/^\}/' "$$tmp/bpl.c" | grep -Fq 'sp_int iv_depth;' || { echo "infer-test: FAIL (a class's own load, or a reopened Kernel, read as a load of a file no tree shows)"; ok=0; }; \
	$(SPINEL) test/builtin_part_inherited_load.rb -c --no-line-map -o "$$tmp/bpi.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (builtin_part_inherited_load: -c)"; ok=0; }; \
	awk '/^struct sp_Report_s \{/,/^\}/' "$$tmp/bpi.c" | grep -Fq 'sp_int iv_depth;' || { echo "infer-test: FAIL (a super in a load no call without a constant receiver finds read as a load of a file)"; ok=0; }; \
	$(SPINEL) test/builtin_part_super_load.rb -c --no-line-map -o "$$tmp/bps.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (builtin_part_super_load: -c)"; ok=0; }; \
	awk '/^struct sp_Report_s \{/,/^\}/' "$$tmp/bps.c" | grep -Fq 'sp_RbVal iv_depth;' || { echo "infer-test: FAIL (a load whose super runs Kernel's read as one that loads no file)"; ok=0; }; \
	$(SPINEL) test/obj_array_concat_operands.rb -c --no-line-map -o "$$tmp/oacat.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (obj_array_concat_operands: -c)"; ok=0; }; \
	[ "$$(grep -E -o -w 'sp_PtrArray \*( ?volatile)? *lv_c[a-z]' "$$tmp/oacat.c" | sed 's/.*[ *]//' | LC_ALL=C sort -u | tr '\n' ' ')" = "lv_ca lv_cl " ] && grep -Fq 'sp_int sp_total(sp_PtrArray * lv_a)' "$$tmp/oacat.c" && awk '/^struct sp_Bag_s \{/,/^\}/' "$$tmp/oacat.c" | grep -Fq 'sp_PolyArray * iv_items;' || { echo "infer-test: FAIL (a concat whose value is thrown away kept the receiver boxed for a returned Array or a literal of one class, or one of another class, an empty [] or a concat whose value is read was narrowed)"; ok=0; }; \
	$(SPINEL) test/toplevel_def_block_override_nil.rb -c --no-line-map -o "$$tmp/tbo.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (toplevel_def_block_override_nil: -c)"; ok=0; }; \
	awk '/^[a-z].* sp_A_first\(.*\{$$/ { on = 1 } on { t = $$0; while (match(t, /switch \(\(self\)->cls_id\)|sp_brk_push|[{}]/)) { w = substr(t, RSTART, RLENGTH); t = substr(t, RSTART + RLENGTH); if (w == "{") { d++; if (sw == 1) { sw = 2; at = d } } else if (w == "}") { if (sw == 2 && d == at) sw = 3; if (--d == 0) on = 0 } else if (w == "sp_brk_push") { n++; if (sw != 2) bad = 1 } else sw = 1 } } END { exit !(sw && n && !bad) }' "$$tmp/tbo.c" || { echo "infer-test: FAIL (a break in the block of a call that a subclass overrides opened its setjmp scope around the switch, for the classes without an override too)"; ok=0; }; \
	$(SPINEL) test/obj_array_tail_dropped.rb -c --no-line-map -o "$$tmp/oatd.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (obj_array_tail_dropped: -c)"; ok=0; }; \
	[ "$$(grep -E -o -w 'sp_PtrArray \*( ?volatile)? *lv_t[a-k]' "$$tmp/oatd.c" | sed 's/.*[ *]//' | LC_ALL=C sort -u | tr '\n' ' ')" = "lv_ta lv_tb lv_tc lv_td lv_te lv_tf lv_tg lv_th lv_ti lv_tj lv_tk " ] || { echo "infer-test: FAIL (a push or concat ending a block whose value is thrown away boxed its receiver: each_with_index, each.with_index, each_index, synchronize, a Thread, a program iterator, loop, step, zip, scan)"; ok=0; }; \
	$(SPINEL) test/obj_array_walk_late_typed_param.rb -c --no-line-map -o "$$tmp/oawl.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (obj_array_walk_late_typed_param: -c)"; ok=0; }; \
	! grep -q 'sp_brk_push' "$$tmp/oawl.c" || { echo "infer-test: FAIL (an object Array a walk on a late-typed parameter fills took its each_with_index onto the Enumerable copy with a setjmp scope: the walk's block value counted as read while the parameter was untyped)"; ok=0; }; \
	$(SPINEL) --int-overflow=promote test/obj_array_tail_dropped.rb -c --no-line-map -o "$$tmp/oatdp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (obj_array_tail_dropped under --int-overflow=promote: a walk on a boxed Integer parameter boxed its Array in the last round, and the each_with_index lowered onto the copy then failed)"; ok=0; }; \
	$(SPINEL) test/yield_write_value_kept.rb -c --no-line-map -o "$$tmp/ywvk.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (yield_write_value_kept: -c)"; ok=0; }; \
	for v in ta ba ca; do grep -Eq "sp_PolyArray \* lv_$$v( |;)" "$$tmp/ywvk.c" || { echo "infer-test: FAIL (a yield stored in a local whose value is consumed by an implicit read, a captured read, or an assignment expression still narrowed its array: lv_$$v)"; ok=0; }; done; \
	$(SPINEL) test/ivar_never_set_reads_nil.rb -c --no-line-map -o "$$tmp/insn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ivar_never_set_reads_nil: -c)"; ok=0; }; \
	awk '/^struct sp_Board_s \{/,/^\}/' "$$tmp/insn.c" | grep -Fq 'sp_int iv_size;' && grep -Eq '^static (inline SP_ALWAYS_INLINE )?void sp_Game_initialize\(sp_Game \*self, sp_oint lv_size' "$$tmp/insn.c" && grep -q 'sp_int sp_Game_limit(sp_Game \*self)' "$$tmp/insn.c" || { echo "infer-test: FAIL (an ivar nothing sets read untyped and boxed what it reached)"; ok=0; }; \
	$(SPINEL) test/infer/object_array_unnamed_method.rb -c --no-line-map -o "$$tmp/oau.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile object_array_unnamed_method)"; exit 1; }; \
	awk '/^struct sp_Store_s \{/,/^\}/' "$$tmp/oau.c" | grep -Fq 'sp_PtrArray * iv_items;' || { echo "infer-test: FAIL (a select a method nothing names answers kept an Array of one class boxed)"; ok=0; }; \
	$(SPINEL) test/infer/object_array_dead_dynamic_read.rb -c --no-line-map -o "$$tmp/oad.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile object_array_dead_dynamic_read)"; ok=0; }; \
	awk '/^struct sp_Store_s \{/,/^\}/' "$$tmp/oad.c" | grep -Fq 'sp_PtrArray * iv_items;' || { echo "infer-test: FAIL (a reader a method nothing names calls on an untyped receiver kept an Array of one class boxed)"; ok=0; }; \
	$(SPINEL) test/infer/object_array_return_value_dropped.rb -c --no-line-map -o "$$tmp/oav.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile object_array_return_value_dropped)"; ok=0; }; \
	awk '/^struct sp_Pool_s \{/,/^\}/' "$$tmp/oav.c" | grep -Fq 'sp_PtrArray * iv_jobs;' || { echo "infer-test: FAIL (a call on a boxed receiver whose value is thrown away kept the Array of one class a method answers boxed)"; ok=0; }; \
	$(SPINEL) test/infer/object_array_yield_value_dropped.rb -c --no-line-map -o "$$tmp/oay.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile object_array_yield_value_dropped)"; ok=0; }; \
	awk '/^struct sp_Pool_s \{/,/^\}/' "$$tmp/oay.c" | grep -Fq 'sp_PtrArray * iv_jobs;' || { echo "infer-test: FAIL (a call ending a block whose yield's value is thrown away kept the Array of one class a method answers boxed)"; ok=0; }; \
	$(SPINEL) test/infer/object_array_yield_class_side.rb -c --no-line-map -o "$$tmp/oac.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile object_array_yield_class_side)"; ok=0; }; \
	awk '/^struct sp_Pool_s \{/,/^\}/' "$$tmp/oac.c" | grep -Fq 'sp_PolyArray * iv_jobs;' || { echo "infer-test: FAIL (a block value read by a yield of a class method was read as thrown away)"; ok=0; }; \
	$(SPINEL) test/is_a_user_class_guard_narrows.rb -c --no-line-map -o "$$tmp/iug.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (is_a_user_class_guard_narrows: -c)"; ok=0; }; \
	grep -q 'sp_Int_tag((sp_Int \*)(sp_Int \*)sp_poly_unbox_cls(lv_x' "$$tmp/iug.c" || { echo "infer-test: FAIL (is_a?(Int) left a guarded call on a user class in boxed dispatch)"; ok=0; }; \
	$(SPINEL) test/obj_array_zip_narrows.rb -c --no-line-map -o "$$tmp/oaz.c" >/dev/null 2>"$$tmp/oaz.err" || { echo "infer-test: FAIL (compile obj_array_zip_narrows)"; exit 1; }; \
	! grep -q 'did not converge' "$$tmp/oaz.err" || { echo "infer-test: FAIL (a zip's first parameter, pinned to its receiver's element class while the receiver still read boxed, was widened and pinned again every round: the fixpoint ran to its cap)"; ok=0; }; \
	[ "$$(awk '/^struct sp_Layer_s \{/,/^\}/' "$$tmp/oaz.c" | grep -c 'sp_PtrArray \* iv_')" = 2 ] || { echo "infer-test: FAIL (a zip over an Array of one class, as receiver or operand, kept it boxed)"; ok=0; }; \
	$(SPINEL) test/object_method_ivar_receivers.rb -c --no-line-map -o "$$tmp/oir.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (object_method_ivar_receivers: -c)"; ok=0; }; \
	grep -q 'static sp_PointValue sp_PointValue_new(' "$$tmp/oir.c" && ! grep -q 'iv_unused;' "$$tmp/oir.c" || { echo "infer-test: FAIL (an Object setter changes unrelated layouts)"; ok=0; }; \
	$(SPINEL) test/string_unpack_int_array.rb -c --no-line-map -o "$$tmp/sui.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (string_unpack_int_array: -c)"; ok=0; }; \
	grep -Fq 'static inline sp_int sp_rb_sum(' "$$tmp/sui.c" || { echo "infer-test: FAIL (a sum over unpack(\"V*\") kept the words boxed)"; ok=0; }; \
	$(SPINEL) test/yield_sites_agree_unboxed.rb -c --no-line-map -o "$$tmp/ysa.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile yield_sites_agree_unboxed)"; ok=0; }; \
	grep -Fq 'static inline sp_int sp_rb_last_of(' "$$tmp/ysa.c" && grep -Fq 'static inline sp_int sp_Tree___enum_s_inject(' "$$tmp/ysa.c" || { echo "infer-test: FAIL (a method whose sites' blocks all answer an Integer returned it boxed, for another method's blocks)"; ok=0; }; \
	$(SPINEL) test/subclass_only_method_answer.rb -c --no-line-map -o "$$tmp/soma.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (subclass_only_method_answer: -c)"; ok=0; }; \
	grep -Fq 'static inline sp_int sp_area_sum(' "$$tmp/soma.c" || { echo "infer-test: FAIL (a method only the subclasses define, called on an object held as their base, answered its Integer boxed)"; ok=0; }; \
	$(SPINEL) test/subclass_only_reader_answer.rb -c --no-line-map -o "$$tmp/sora.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (subclass_only_reader_answer: -c)"; ok=0; }; \
	grep -Fq 'static inline sp_float sp_rb_w_sum(' "$$tmp/sora.c" || { echo "infer-test: FAIL (an attr_reader only the subclasses define, called on an object held as their base, answered its Float boxed)"; ok=0; }; \
	$(SPINEL) test/infer/hash_nonnil_key_stays_typed.rb -c --no-line-map -o "$$tmp/hnk.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (hash_nonnil_key_stays_typed: -c)"; ok=0; }; \
	! grep -q 'sp_PolyPolyHash_new' "$$tmp/hnk.c" || { echo "infer-test: FAIL (a key a guard or an || keeps from nil boxed the Hash it is stored in)"; ok=0; }; \
	$(SPINEL) test/hash_store_boxed_unbounded.rb -c --no-line-map -o "$$tmp/hbu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (hash_store_boxed_unbounded: -c)"; ok=0; }; \
	! grep -q 'sp_PolyPolyHash_new' "$$tmp/hbu.c" || { echo "infer-test: FAIL (an unbounded boxed store widened a known Hash)"; ok=0; }; \
	$(SPINEL) test/infer/method_capture_push_keeps_int_array.rb -c --no-line-map -o "$$tmp/mcp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (method_capture_push_keeps_int_array: -c)"; ok=0; }; \
	{ ! grep -q 'sp_PolyArray_new' "$$tmp/mcp.c" && grep -q 'sp_IntArray \* lv_out' "$$tmp/mcp.c" && grep -q 'sp_IntArray \* lv_t' "$$tmp/mcp.c"; } || { echo "infer-test: FAIL (an Integer store through a Method of << or push boxed the Array of Integers it fits)"; ok=0; }; \
	$(SPINEL) test/hash_key_walk_param_same_name.rb -c --no-line-map -o "$$tmp/hkw.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (hash_key_walk_param_same_name: -c)"; ok=0; }; \
	grep -Fq 'static inline sp_StrIntHash * sp_A_s_w(' "$$tmp/hkw.c" && grep -Eq '^static inline sp_Str[A-Za-z]*Hash \* sp_TodoApp_s_tag_counts\(' "$$tmp/hkw.c" || { echo "infer-test: FAIL (a walk parameter boxed for a round keyed its empty Hash poly)"; ok=0; }; \
	$(SPINEL) test/container_alias_untracked_local.rb -c --no-line-map -o "$$tmp/cau.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (container_alias_untracked_local: -c)"; ok=0; }; \
	awk '/^struct sp_Area_s \{/,/^\}/' "$$tmp/cau.c" | grep -Fq 'sp_StrArray * iv_except;' || { echo "infer-test: FAIL (a local that may hold an untracked container joined an alias group and widened an Array[String])"; ok=0; }; \
	$(SPINEL) test/ivar_push_unsettled_block_value.rb -c --no-line-map -o "$$tmp/ipu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ivar_push_unsettled_block_value: -c)"; ok=0; }; \
	awk '/^struct sp_Jar_s \{/,/^\}/' "$$tmp/ipu.c" | grep -Fq 'sp_StrStrHash * iv_values;' || { echo "infer-test: FAIL (a push of a block value not typed yet made an ivar the poly Array and widened a Hash[String, String])"; ok=0; }; \
	$(SPINEL) test/struct_member_index_op_write_box.rb -c --no-line-map -o "$$tmp/smo.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (struct_member_index_op_write_box: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_Point_s \{/,/^\}/' "$$tmp/smo.c" | grep -c 'sp_int iv_[xy];')" = 2 ] && awk '/^struct sp_Pair_s \{/,/^\}/' "$$tmp/smo.c" | grep -q 'sp_RbVal iv_a;' && awk '/^struct sp_Cell_s \{/,/^\}/' "$$tmp/smo.c" | grep -q 'sp_String \* iv_v;' && awk '/^struct sp_Cell_s \{/,/^\}/' "$$tmp/smo.c" | grep -q 'sp_RbVal iv_w;' || { echo "infer-test: FAIL (an index op-write through a box typed a Struct the box cannot hold, or not one it can)"; ok=0; }; \
	$(SPINEL) test/ivar_op_write_numeric_promotes.rb -c --no-line-map -o "$$tmp/iow.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ivar_op_write_numeric_promotes: -c)"; ok=0; }; \
	[ "$$(grep -E -o '(sp_float|sp_RbVal) iv_(f|g|wins|i|c|s|v|d);' "$$tmp/iow.c" | LC_ALL=C sort -u | tr '\n' ' ')" = "sp_RbVal iv_c; sp_RbVal iv_i; sp_RbVal iv_s; sp_float iv_d; sp_float iv_f; sp_float iv_g; sp_float iv_v; sp_float iv_wins; " ] && [ "$$(grep -E -c '^(static )?sp_ofloat civ_(Counter_total|toplevel_t)( =[^;]*)?;' "$$tmp/iow.c")" = 2 ] || { echo "infer-test: FAIL (a Float ivar's arithmetic op-write with an Integer operand boxed the slot, or a mixed, boxed-operand or shift op-write narrowed one)"; ok=0; }; \
	$(SPINEL) test/attr_reader_float_ivar_unset_stays_float.rb -c --no-line-map -o "$$tmp/arf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (attr_reader_float_ivar_unset_stays_float: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_[A-Za-z]+_s \{/ { c = $$2 } /^\}/ { c = "" } c && /iv_(v|w|t|b|f);/ { print c, $$1, $$NF }' "$$tmp/arf.c" | tr '\n' ' ')" = "sp_NoInit_s sp_float iv_v; sp_Acc_s sp_float iv_w; sp_NilInit_s sp_float iv_t; sp_Base_s sp_float iv_b; sp_Kid_s sp_float iv_b; sp_Fill_s sp_float iv_f; sp_Seven_s sp_int iv_v; " ] || { echo "infer-test: FAIL (an attr_reader's Float ivar no initialize assigns boxed its slot)"; ok=0; }; \
	$(SPINEL) test/boxed_string_only_transforms.rb -c --no-line-map -o "$$tmp/bst.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (boxed_string_only_transforms: -c)"; ok=0; }; \
	! grep -q 'sp_RbVal lv_r_' "$$tmp/bst.c" || { echo "infer-test: FAIL (a String-only transform on a boxed String answered boxed)"; ok=0; }; \
	$(SPINEL) test/boxed_string_own_method_answers.rb -c --no-line-map -o "$$tmp/bso.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (boxed_string_own_method_answers: -c)"; ok=0; }; \
	[ "$$(grep -o 'sp_RbVal lv_r_[a-z_]*' "$$tmp/bso.c" | sort -u | tr '\n' ' ')" = "sp_RbVal lv_r_b sp_RbVal lv_r_strip " ] || { echo "infer-test: FAIL (a program class's own b or strip answering a non-String lost its answer, or its to_str answering a String boxed the call)"; ok=0; }; \
	$(SPINEL) test/tuple_taken_apart_keeps_table.rb -c --no-line-map -o "$$tmp/tak.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (tuple_taken_apart_keeps_table: -c)"; ok=0; }; \
	[ "$$(grep -E -o -w 'sp_PtrArray \*( ?volatile)? *(lv_(tw_a|tw_b|gr_m|pt_a|pt_b|lp_a|en_a)|cst_(COLS|SIZES))' "$$tmp/tak.c" | sed 's/.*[ *]//' | LC_ALL=C sort -u | tr '\n' ' ')" = "cst_COLS cst_SIZES lv_en_a lv_gr_m lv_lp_a lv_pt_a lv_pt_b lv_tw_a lv_tw_b " ] && ! grep -E -q -w 'sp_PtrArray \*( ?volatile)? *lv_(sh_a|sh_b|kp_a|se_a|sp_a|sp_rest|ea_a|ea_c)' "$$tmp/tak.c" || { echo "infer-test: FAIL (a table handed out in a tuple taken apart where it lands lost its kind, or one whose tuple goes elsewhere was narrowed)"; ok=0; }; \
	$(SPINEL) test/tuple_taken_apart_in_branch_or_walk.rb -c --no-line-map -o "$$tmp/tbw.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (tuple_taken_apart_in_branch_or_walk: -c)"; ok=0; }; \
	[ "$$(grep -E -o -w 'sp_PtrArray \*( ?volatile)? *lv_[a-z]+_a' "$$tmp/tbw.c" | sed 's/.*[ *]//' | LC_ALL=C sort -u | tr '\n' ' ')" = "lv_ar_a lv_wk_a " ] || { echo "infer-test: FAIL (a tuple taken apart in a thrown-away arm or a walk block lost its table, or one whose value is read was narrowed)"; ok=0; }; \
	$(SPINEL) test/tuple_taken_apart_redefined_walk.rb -c --no-line-map -o "$$tmp/trw.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (tuple_taken_apart_redefined_walk: -c)"; ok=0; }; \
	! grep -E -q -w 'sp_PtrArray \*( ?volatile)? *lv_(tm_a|ew_a)' "$$tmp/trw.c" || { echo "infer-test: FAIL (a tuple taken apart in the block of a walk the program redefines was narrowed)"; ok=0; }; \
	$(SPINEL) test/identity_helper_arg_dropped.rb -c --no-line-map -o "$$tmp/iha.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (identity_helper_arg_dropped: -c)"; ok=0; }; \
	[ "$$(grep -E -o -w 'sp_PtrArray \*( ?volatile)? *(cst_SH_TBL|lv_(sh_loc|sh_flt|lp_t|cd_t|eb_t|ls_t))' "$$tmp/iha.c" | sed 's/.*[ *]//' | LC_ALL=C sort -u | tr '\n' ' ')" = "cst_SH_TBL lv_cd_t lv_eb_t lv_lp_t lv_ls_t lv_sh_flt lv_sh_loc " ] && ! grep -E -q -w 'sp_PtrArray \*( ?volatile)? *lv_(kp_t|kd_t|an_t|ld_t|yl_t|dm_t|ho_t)' "$$tmp/iha.c" || { echo "infer-test: FAIL (a table handed to a helper that only answers it back, the answer dropped, stayed boxed, or one the helper keeps was narrowed)"; ok=0; }; \
	if [ -f "$(RBS_INC)/rbs/parser.h" ]; then \
	! grep -E -q -w 'sp_PtrArray \*( ?volatile)? *lv_rb_t' "$$tmp/iha.c" || { echo "infer-test: FAIL (a table handed to a parameter an RBS signature types as an Array was narrowed)"; ok=0; }; \
	else echo "infer-test: identity_helper_arg_dropped's RBS-typed parameter skipped (no rbs parser)"; fi; \
	$(SPINEL) test/index_read_unsettled_local.rb -c --no-line-map -o "$$tmp/iru.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (index_read_unsettled_local: -c)"; ok=0; }; \
	! grep -q -w 'sp_RbVal lv_line' "$$tmp/iru.c" || { echo "infer-test: FAIL (an index read guessed a settling local a Hash and boxed a block parameter)"; ok=0; }; \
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
	setting_body() { b=$$(awk '/^static.*sp_setting\(.*\) \{/,/^}/' "$$1"); [ -n "$$b" ] || return 1; printf '%s\n' "$$b"; \
	  for h in $$(printf '%s\n' "$$b" | grep -o 'sp_pd_[A-Za-z0-9_]*' | sort -u); do \
	    awk -v h="$$h" 'index($$0, "static") == 1 && index($$0, " " h "(") && !/;$$/ { print; on = /\{$$/; next } on { print } on && /^}/ { on = 0 }' "$$1"; done; }; \
	if b=$$(setting_body "$$tmp/cvn.c"); then \
	  ! printf '%s\n' "$$b" | grep -q 'sp_Money_to_i' || { echo "infer-test: FAIL (new on a builtin part made every class, and a parsed setting's to_i dispatched to Money, #10303)"; ok=0; }; \
	else echo "infer-test: FAIL (class_value_new_builtin_part: no sp_setting in its C to check)"; ok=0; fi; \
	$(SPINEL) test/native_func_answer_own.rb -c --no-line-map -o "$$tmp/nfa.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (native_func_answer_own: -c)"; ok=0; }; \
	if b=$$(setting_body "$$tmp/nfa.c"); then \
	  ! printf '%s\n' "$$b" | grep -q 'sp_Money_to_i' || { echo "infer-test: FAIL (a native_func's twin answered what another call handed it, and a parsed setting's to_i dispatched to Money, #10303)"; ok=0; }; \
	else echo "infer-test: FAIL (native_func_answer_own: no sp_setting in its C to check)"; ok=0; fi; \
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
	[ "$$(awk '/^struct sp_Shelf_s \{/,/^\}/' "$$tmp/irm.c" | grep -cE 'sp_PtrArray \* iv_(items|tags);')" = 2 ] || { echo "infer-test: FAIL (a Struct or Data member, its constructor keyword or its each_pair boxed another class's ivar table of the name)"; ok=0; }; \
	[ "$$(awk '/^struct sp_Crate_s \{/,/^\}/' "$$tmp/irm.c" | grep -cE 'sp_PolyArray \* iv_(boxes|lids);')" = 2 ] || { echo "infer-test: FAIL (an ivar table send or a computed name reaches narrowed)"; ok=0; }; \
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
	[ "$$(awk '/^static [^(]* sp_(rb_)?dot_ewi\(.*\{$$/,/^}$$/' "$$tmp/ecr.c" | grep -oE '_hcv[0-9]+_[0-9]+\[' | sort -u | wc -l | tr -d ' ')" = 2 ] || \
	  { echo "infer-test: FAIL (an each_with_index no longer reads its element and the other array at the counter in place: hcv_begin_walk, dot_ewi)"; ok=0; }; \
	[ "$$(awk '/^static [^(]* sp_(rb_)?idot_ewi\(.*\{$$/,/^}$$/' "$$tmp/ecr.c" | grep -oE '_hcv[0-9]+_[0-9]+\[' | sort -u | wc -l | tr -d ' ')" = 2 ] || \
	  { echo "infer-test: FAIL (an each_with_index no longer reads its element and the other array at the counter in place: hcv_begin_walk, idot_ewi)"; ok=0; }; \
	[ "$$(awk '/^static [^(]* sp_(rb_)?dot_count\(.*\{$$/,/^\}/' "$$tmp/ecr.c" | grep -oE '_hcv[0-9]+_[0-9]+\[' | sort -u | wc -l | tr -d ' ')" = 2 ] || \
	  { echo "infer-test: FAIL (a counted each no longer reads its element and the other array at the counter in place: hcv_begin_walk, dot_count)"; ok=0; }; \
	$(SPINEL) test/each_with_index_map_typed.rb -c --no-line-map -o "$$tmp/ewm.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (each_with_index_map_typed: -c)"; ok=0; }; \
	[ "$$(grep -cE '^static [^(]*sp_(Float|Int)Array \* sp_(rb_)?(fmap|imap|wmap|wmap1)\(.*\{$$' "$$tmp/ewm.c")" = 4 ] || \
	  { echo "infer-test: FAIL (each_with_index_map_typed: each_with_index.map / each.with_index.map no longer answers a typed Array: infer_indexed_each_terminal)"; ok=0; }; \
	[ "$$(awk '/^static [^(]* sp_(rb_)?(fmap|imap|wmap|wmap1)\(.*\{$$/,/^\}/' "$$tmp/ewm.c" | grep -c 'Array_new_fresh')" = 4 ] || \
	  { echo "infer-test: FAIL (each_with_index_map_typed: each_with_index.map no longer fills its result at the receiver length: map_fills_fresh)"; ok=0; }; \
	$(SPINEL) test/inlined_cell_made_at_capture.rb -c --no-line-map -o "$$tmp/icc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (inlined_cell_made_at_capture: -c)"; ok=0; }; \
	for f in ewi_sum pair_sum register; do \
	  [ "$$(grep -cE "^static [^(]* sp_(rb_)?$$f\\(.*\\{\$$" "$$tmp/icc.c")" = 1 ] || \
	    { echo "infer-test: FAIL (inlined_cell_made_at_capture: $$f is no longer one function under its name, so the checks below read nothing)"; ok=0; }; \
	done; \
	[ "$$(awk '/^static [^(]* sp_(rb_)?ewi_sum\(.*\{$$/,/^\}/' "$$tmp/icc.c" | grep -c 'sp_gc_alloc')" = 0 ] || \
	  { echo "infer-test: FAIL (a block each_with_index makes the cell its blockless arm's Enumerator captures at every call: emit_inlined_local_decl, cdefer_finish)"; ok=0; }; \
	[ "$$(awk '/^static [^(]* sp_(rb_)?pair_sum\(.*\{$$/,/^\}/' "$$tmp/icc.c" | grep -c 'sp_gc_alloc')" = 0 ] || \
	  { echo "infer-test: FAIL (an inlined user method makes the cell its other arm's closure captures at every call: emit_inlined_local_decl, cdefer_finish)"; ok=0; }; \
	[ "$$(awk '/^static [^(]* sp_(rb_)?register\(.*\{$$/,/^\}/' "$$tmp/icc.c" | grep -c 'if (!_cellh__y')" -ge 1 ] || \
	  { echo "infer-test: FAIL (an inlined method's cell whose closure runs is no longer made where the closure takes it: emit_inlined_local_decl, cdefer_finish)"; ok=0; }; \
	for t in aset push opw; do \
	  $(SPINEL) test/transient_box_$${t}_keeps_float_array.rb -c --no-line-map -o "$$tmp/tb_$$t.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (transient_box_$${t}_keeps_float_array: -c)"; ok=0; }; \
	  [ "$$(grep -c 'sp_FloatArray \* iv_pr;' "$$tmp/tb_$$t.c")" = 1 ] || \
	    { echo "infer-test: FAIL (transient_box_$${t}_keeps_float_array: a value boxed only until the re-narrow widened @pr for good through the local aliasing it: propagate_alias_widening, alias_ivar_widened)"; ok=0; }; \
	done; \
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
	[ "$$(grep -cE '^static inline [^(;]* sp_(run|count)\(sp_RbVal lv_ops[^;]*\{$$' "$$tmp/pse.c")" = 2 ] || { echo "infer-test: FAIL (poly_each_struct_elsewhere: run or count not found)"; ok=0; }; \
	[ "$$(awk '/^static inline [^(;]* sp_(run|count)\(sp_RbVal lv_ops[^;]*\{$$/,/^\}/' "$$tmp/pse.c" | grep -c 'sp_proc_new')" = 0 ] || { echo "infer-test: FAIL (a block over a boxed Array became a proc because a Struct the receiver cannot hold has an each)"; ok=0; }; \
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
	$(SPINEL) test/typed_seed_call_arg.rb -c --no-line-map -o "$$tmp/tsa.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (typed_seed_call_arg: -c)"; ok=0; }; \
	grep -q 'sp_M_s_node(sp_String \* lv_name, sp_PtrArray \* lv_attrs)' "$$tmp/tsa.c" && grep -q 'sp_M_s_grow(sp_PtrArray \* lv_attrs, sp_int lv_k)' "$$tmp/tsa.c" && grep -q 'sp_M_s_total(sp_PtrArray \* lv_attrs)' "$$tmp/tsa.c" || { echo "infer-test: FAIL (an empty \`[]\` or an \`Array.new(n) { W.new }\` passed as an argument boxed its parameter)"; ok=0; }; \
	grep -q 'sp_M_s_mixed(sp_PolyArray \* lv_xs)' "$$tmp/tsa.c" || { echo "infer-test: FAIL (an argument of another class or a subclass narrowed a parameter to one class's Array)"; ok=0; }; \
	$(SPINEL) test/default_seed_param.rb -c --no-line-map -o "$$tmp/dsp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (default_seed_param: -c)"; ok=0; }; \
	grep -q 'sp_M_s_node(sp_String \* lv_name, sp_PtrArray \* lv_attrs)' "$$tmp/dsp.c" && grep -q 'sp_M_s_lit(sp_PtrArray \* lv_attrs)' "$$tmp/dsp.c" && grep -q 'sp_M_s_grow(sp_int lv_k, sp_PtrArray \* lv_attrs)' "$$tmp/dsp.c" && grep -q 'sp_M_s_rows(sp_PtrArray \* lv_rs)' "$$tmp/dsp.c" && grep -q 'sp_Holder_pick(sp_Holder \*self, sp_PtrArray \* lv_attrs)' "$$tmp/dsp.c" || { echo "infer-test: FAIL (a call that leaves an Array parameter to its default boxed the parameter)"; ok=0; }; \
	grep -q 'sp_M_s_mixed(sp_PolyArray \* lv_xs)' "$$tmp/dsp.c" || { echo "infer-test: FAIL (a default of one class narrowed a parameter another class is passed to)"; ok=0; }; \
	$(SPINEL) test/ivar_table_dynamic_call_held_classes.rb -c --no-line-map -o "$$tmp/idc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ivar_table_dynamic_call_held_classes: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Reader|Ledger|Board)_s \{/,/^\}/' "$$tmp/idc.c" | grep -cE 'sp_PtrArray \* iv_(items|rows);')" = 3 ] && grep -q 'sp_Ranker_pick(sp_Ranker \*self, sp_PtrArray \* lv_t)' "$$tmp/idc.c" || { echo "infer-test: FAIL (a call on a boxed value boxed a table of a class the value never holds)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Scan|Shelf)_s \{/,/^\}/' "$$tmp/idc.c" | grep -c 'sp_PolyArray \* iv_items;')" = 2 ] && grep -q 'sp_Sorter_pick(sp_Sorter \*self, sp_PolyArray \* lv_t)' "$$tmp/idc.c" && grep -q 'sp_Press_s_pick(sp_PolyArray \* lv_rows)' "$$tmp/idc.c" || { echo "infer-test: FAIL (a table a call on a boxed value reaches narrowed)"; ok=0; }; \
	$(SPINEL) test/object_array_constant.rb -c --no-line-map -o "$$tmp/oac.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (object_array_constant: -c)"; ok=0; }; \
	[ "$$(grep -cE '^static sp_PtrArray \* cst_(PLANETS|STARS|RING) = NULL;' "$$tmp/oac.c")" = 3 ] || { echo "infer-test: FAIL (a constant table of objects stayed boxed)"; ok=0; }; \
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
	for f in type join; do \
	  $(SPINEL) test/native_class_subclass_dispatch_$$f.rb -c --no-line-map -o "$$tmp/ncsd.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (native_class_subclass_dispatch_$$f: -c)"; ok=0; }; \
	  grep -Eq 'sp_IntArray \*( ?volatile)? *lv_f[lj][ ;]' "$$tmp/ncsd.c" || { echo "infer-test: FAIL (native_class_subclass_dispatch_$$f: an IO::Buffer the receiver never holds stayed an arm of a base class's dispatch and typed its subclasses' answer poly)"; ok=0; }; \
	done; \
	for sup in LoadError NoMemoryError SystemCallError SystemStackError; do \
	  sed "s/^class NotFound < LoadError; end/class NotFound < $$sup; end/" test/exception_superclass_name_answer.rb > "$$tmp/esn.rb"; \
	  $(SPINEL) "$$tmp/esn.rb" -c --no-line-map -o "$$tmp/esn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (exception_superclass_name_answer under $$sup: -c)"; ok=0; }; \
	  grep -q 'sp_int sp_width(sp_Exception \* lv_e)' "$$tmp/esn.c" || { echo "infer-test: FAIL (a class under $$sup counted as a NameError, and a rescued NameError's name answered any value)"; ok=0; }; \
	done; \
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
	for t in $(patsubst test/%.rb,%,$(call rb_grep,-l '^\# spinel: infer-ivar-get$$',test)); do \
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
	grep -A1 -E 'sp_Vec \* _t[0-9]+ = lv_isect;' "$$tmp/rsl.c" | grep -qE '(SP_GC_ROOT\(|_gcf\.v\[[0-9]+\] = SP_GC_SLOT_PTR\()_t' || { echo "infer-test: FAIL (a local its statement rebinds lost its argument temp's root)"; ok=0; }; \
	for cap in fib proc; do \
	  grep -q "typedef struct { sp_String \* \*c_s; } _$${cap}_cap_" "$$tmp/bsv.c" || { echo "infer-test: FAIL (an owned $$cap capture became a borrowed volatile slot)"; ok=0; }; \
	done; \
	grep -q 'sp_handle_bound(sp_String \* lv_s) {' "$$tmp/bsv.c" || { echo "infer-test: FAIL (a bound Method lost its shared String handle ABI)"; ok=0; }; \
	$(SPINEL) test/gc_root_fixed_param_arg.rb -c --no-line-map -o "$$tmp/rfp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (gc_root_fixed_param_arg: -c)"; ok=0; }; \
	awk '/ sp_Interp_visit\(sp_Interp \*self, .*\) \{/,/^}/' "$$tmp/rfp.c" > "$$tmp/rfp_v.c"; \
	awk '/ sp_Interp_walk\(sp_Interp \*self, .*\) \{/,/^}/' "$$tmp/rfp.c" > "$$tmp/rfp_w.c"; \
	grep -Eq '_t[0-9]+ = lv_env;' "$$tmp/rfp_v.c" && ! grep -A1 -E '_t[0-9]+ = lv_env;' "$$tmp/rfp_v.c" | grep -qE 'SP_GC_ROOT|SP_GC_SLOT_PTR' || { echo "infer-test: FAIL (a parameter the method never reassigns is copied into a rooted argument temp)"; ok=0; }; \
	grep -A1 -E '_t[0-9]+ = lv_env;' "$$tmp/rfp_w.c" | grep -qE '(SP_GC_ROOT\(|_gcf\.v\[[0-9]+\] = SP_GC_SLOT_PTR\()_t' || { echo "infer-test: FAIL (a reassigned parameter's argument temp lost its root)"; ok=0; }; \
	$(SPINEL) test/proc_param_reassigned_root.rb -c --no-line-map -o "$$tmp/ppr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (proc_param_reassigned_root: -c)"; ok=0; }; \
	grep -A1 -E 'sp_Box \* lv_B[0-9]+_[0-9]+_box = \(argc > 0\)' "$$tmp/ppr.c" | grep -qE 'SP_GC_ENTRY_PTR\(lv_B[0-9]+_[0-9]+_box\)' || { echo "infer-test: FAIL (a lambda parameter its body reassigns is not rooted)"; ok=0; }; \
	grep -qE 'sp_Box \* lv_B[0-9]+_[0-9]+_kept = \(argc > 0\)' "$$tmp/ppr.c" && \
	! grep -A1 -E 'sp_Box \* lv_B[0-9]+_[0-9]+_kept = \(argc > 0\)' "$$tmp/ppr.c" | grep -qE 'SP_GC_ENTRY_PTR\(lv_B[0-9]+_[0-9]+_kept\)' || { echo "infer-test: FAIL (a lambda parameter its body never reassigns is rooted)"; ok=0; }; \
	$(SPINEL) test/subdispatch_box_unrooted.rb -c --no-line-map -o "$$tmp/sbu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (subdispatch_box_unrooted: -c)"; ok=0; }; \
	grep -qE 'sp_RbVal _t[0-9]+ = sp_box_nullable_obj_dyn\(\(void \*\)\(lv_B[0-9]+_[0-9]+_fast\), 0\);' "$$tmp/sbu.c" && \
	! grep -qE '_gcf\.v\[[0-9]+\] = sp_box_nullable_obj_dyn\(\(void \*\)\(lv_B[0-9]+_[0-9]+_fast\)' "$$tmp/sbu.c" || { echo "infer-test: FAIL (a subclass dispatch's box of a local nothing in its statement rebinds is rooted)"; ok=0; }; \
	grep -qE '_gcf\.v\[[0-9]+\] = _t[0-9]+; (sp_RbVal|sp_int) _t[0-9]+ = (sp_box_nil\(\)|0); switch \(_gcf\.v\[[0-9]+\]\.cls_id\) \{ case [0-9]+: _t[0-9]+ = (sp_box_int\()?sp_Circle_moved_area' "$$tmp/sbu.c" || { echo "infer-test: FAIL (a subclass dispatch's box of a local its arguments rebind lost its root)"; ok=0; }; \
	$(SPINEL) test/subdispatch_box_in_call.rb -c --no-line-map -o "$$tmp/sbc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (subdispatch_box_in_call: -c)"; ok=0; }; \
	grep -qE '\(\{ sp_RbVal _t[0-9]+ = sp_box_nullable_obj_dyn\(\(void \*\)\(lv_B[0-9]+_[0-9]+_shape\), 0\); sp_int _t[0-9]+ = lv_B[0-9]+_[0-9]+_i;' "$$tmp/sbc.c" && \
	! grep -qE '_gcf\.v\[[0-9]+\] = sp_box_nullable_obj_dyn\(\(void \*\)\(lv_B[0-9]+_[0-9]+_(shape|s)\)' "$$tmp/sbc.c" || { echo "infer-test: FAIL (a subclass dispatch's receiver, a local its call leaves bound, is boxed into the frame's roots ahead of the call)"; ok=0; }; \
	$(SPINEL) test/gc_roots_cannot_collect.rb -c --no-line-map -o "$$tmp/box_root.c" >/dev/null 2>&1 && \
	grep -q 'sp_Box_new(); SP_GC_ROOT(_t' "$$tmp/box_root.c" || { echo "infer-test: FAIL (boxing a Rational can collect the attribute writer receiver)"; ok=0; }; \
	$(SPINEL) test/subdispatch_copy_unrooted.rb -c --no-line-map -o "$$tmp/scu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (subdispatch_copy_unrooted: -c)"; ok=0; }; \
	grep -qE '_gcf\.v\[[0-9]+\] = sp_box_nullable_obj_dyn\(\(void \*\)\(\(lv_a\)->iv_shape\), 0\);' "$$tmp/scu.c" || { echo "infer-test: FAIL (a subclass dispatch's box of a call's answer lost its root)"; ok=0; }; \
	grep -qE '\(\{ sp_RbVal _t[0-9]+ = _gcf\.v\[[0-9]+\]; sp_int _t[0-9]+ = lv_B[0-9]+_[0-9]+_i; sp_int _t[0-9]+ = 0; switch \(_t[0-9]+\.cls_id\)' "$$tmp/scu.c" || { echo "infer-test: FAIL (a subclass dispatch roots its copy of a box its hold already rooted)"; ok=0; }; \
	$(SPINEL) test/each_with_index_dead_enum_arm.rb -c --no-line-map -o "$$tmp/ewde.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (each_with_index_dead_enum_arm: -c)"; ok=0; }; \
	awk '/ sp_weighted\(sp_FloatArray \* lv_a\) \{ *$$/,/^}/' "$$tmp/ewde.c" > "$$tmp/ewde_w.c"; \
	grep -qE 'lv_s \+= ' "$$tmp/ewde_w.c" && \
	! grep -qE '_cell[vh]?__y[0-9]+_recv|qeach_with_index_[0-9]+_y\b|SP_GC_ROOT_RBVAL' "$$tmp/ewde_w.c" || { echo "infer-test: FAIL (the block form of each_with_index declares and roots the locals of the Enumerator arm it leaves out)"; ok=0; }; \
	$(SPINEL) test/each_with_index_dead_cell_rescue.rb -c --no-line-map -o "$$tmp/ewdr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (each_with_index_dead_cell_rescue: -c)"; ok=0; }; \
	for f in w_rescue w_ensure w_catch w_loop w_sync w_before; do \
	  awk "/^static [^(]* sp_(rb_)?$$f\\(.*\\{\$$/,/^}/" "$$tmp/ewdr.c" > "$$tmp/ewdr_f.c"; \
	  grep -qE 'lv_s \+= ' "$$tmp/ewdr_f.c" && \
	  ! grep -qE '_cell[vh]?__y[0-9]+_recv' "$$tmp/ewdr_f.c" || { echo "infer-test: FAIL (each_with_index in $$f, beside a setjmp, makes the cell of the Enumerator arm it leaves out: cdefer_finish)"; ok=0; }; \
	done; \
	for f in kept kept_inside; do \
	  awk "/^static [^(]* sp_(rb_)?$$f\\(.*\\{\$$/,/^}/" "$$tmp/ewdr.c" > "$$tmp/ewdr_k.c"; \
	  for v in s a; do \
	    awk -v v="$$v" 'index($$0, "_cell_" v " = _cellh_" v " = (") && /sp_gc_alloc\(/ && !index($$0, "if (!_cellh_") && !sj { m = 1 } /setjmp\(/ { sj = 1 } END { exit !(m && sj) }' "$$tmp/ewdr_k.c" || \
	      { echo "infer-test: FAIL (each_with_index_dead_cell_rescue: $$v, which a lambda in $$f takes under a rescue, is no longer made on entry ahead of the setjmp)"; ok=0; }; \
	  done; \
	done; \
	$(SPINEL) test/frame_slot_pointer_temp.rb -c --no-line-map -o "$$tmp/fsp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (frame_slot_pointer_temp: -c)"; ok=0; }; \
	grep -qE 'sp_Node \* _t[0-9]+ = sp_pick\(lv_i\); _gcf\.v\[[0-9]+\] = SP_GC_SLOT_PTR\(_t[0-9]+\);' "$$tmp/fsp.c" && \
	! grep -qE 'sp_Node \* _t[0-9]+ = sp_pick\(lv_i\); SP_GC_ROOT\(' "$$tmp/fsp.c" || { echo "infer-test: FAIL (a pointer temporary's root inside a loop is a push and a pop where a frame slot can hold it)"; ok=0; }; \
	grep -qE 'sp_Acc \* _t[0-9]+ = lv_x; SP_GC_ROOT\(_t[0-9]+\);' "$$tmp/fsp.c" && \
	! grep -qE 'sp_Acc \* _t[0-9]+ = lv_x; _gcf\.v\[[0-9]+\] = SP_GC_SLOT_PTR' "$$tmp/fsp.c" || { echo "infer-test: FAIL (a frame slot holds a temporary whose scope a break leaves past the slot's clear)"; ok=0; }; \
	! grep -qE '[^(]\{ *_gcf\.v\[[0-9]+\] = SP_GC_SLOT_PTR\(NULL\);' "$$tmp/fsp.c" || { echo "infer-test: FAIL (a frame slot is cleared where its block opens: one clear a pass, where the block closes, matches the root's push and pop)"; ok=0; }; \
	grep -qE '_gcf\.v\[[0-9]+\] = SP_GC_SLOT_PTR\(NULL\); break;' "$$tmp/fsp.c" || { echo "infer-test: FAIL (a case arm in a loop keeps its roots: its closing break is no jump past the slot's clear, which goes before it)"; ok=0; }; \
	awk '/ sp_(rb_)?cold\(sp_int lv_i.*\{ *$$/,/^}/' "$$tmp/fsp.c" > "$$tmp/fsp_cold.c"; \
	grep -q 'SP_GC_ROOT(_t' "$$tmp/fsp_cold.c" && ! grep -q 'SP_GC_SLOT_PTR(_t' "$$tmp/fsp_cold.c" || { echo "infer-test: FAIL (a root outside any loop takes a frame slot the frame lacks: the frame is zeroed on every call, where the root is pushed only when its branch runs)"; ok=0; }; \
	awk '/ sp_(rb_)?cold_loop\(sp_int lv_i.*\{ *$$/,/^}/' "$$tmp/fsp.c" > "$$tmp/fsp_cl.c"; \
	grep -q 'SP_GC_ROOT(_t' "$$tmp/fsp_cl.c" && ! grep -q 'SP_GC_SLOT_PTR(_t' "$$tmp/fsp_cl.c" || { echo "infer-test: FAIL (a loop under a branch takes a frame slot the frame lacks: every call pays for the zeroing, only the calls taking the branch for the loop's passes)"; ok=0; }; \
	awk '/ sp_(rb_)?tern_loop\(sp_int lv_i.*\{ *$$/,/^}/' "$$tmp/fsp.c" > "$$tmp/fsp_tl.c"; \
	grep -q 'SP_GC_ROOT(_t' "$$tmp/fsp_tl.c" && ! grep -q 'SP_GC_SLOT_PTR(_t' "$$tmp/fsp_tl.c" || { echo "infer-test: FAIL (a loop in a conditional expression's arm takes a frame slot the frame lacks: every call pays for the zeroing, only the calls taking the arm for the loop's passes)"; ok=0; }; \
	grep -A1 'sp_Maker \* _t[0-9]* = SP_FENCED(sp_Maker_new(lv_k));' "$$tmp/fsp.c" | grep -q 'SP_GC_ROOT(_t' || { echo "infer-test: FAIL (a frame slot holds a temporary in a rescued body: a raise leaves it past the slot's clear, where the landing drops a root)"; ok=0; }; \
	$(SPINEL) test/infer/hash_one_class_each_value.rb -c --no-line-map -o "$$tmp/hoc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (hash_one_class_each_value: -c)"; ok=0; }; \
	grep -q 'sp_Item \* lv_B[0-9]*_[A-Za-z0-9_]*_it' "$$tmp/hoc.c" && grep -q 'sp_Item_describe((sp_Item \*)lv_B[0-9]*_[A-Za-z0-9_]*_it)' "$$tmp/hoc.c" || { echo "infer-test: FAIL (#4846 a one-class hash's each_value is not typed)"; ok=0; }; \
	$(SPINEL) test/hc_store_targeted_refresh.rb -c --no-line-map -o "$$tmp/hstr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (hc_store_targeted_refresh: -c)"; ok=0; }; \
	grep -Eq 'sp_IntArray_set\(lv_a, _t[0-9]+, _t[0-9]+\), _SP_HCRI[0-9]+\(lv_a\)' "$$tmp/hstr.c" || { echo "infer-test: FAIL (a store's slow path in a cached loop reads every cached header again, not its receiver's)"; ok=0; }; \
	grep -Eq 'sp_FloatArray_set\(lv_f, _t[0-9]+, _t[0-9]+\), _SP_HCRF[0-9]+\(lv_f\)' "$$tmp/hstr.c" || { echo "infer-test: FAIL (a Float store's slow path in a cached loop reads every cached header again, not its receiver's)"; ok=0; }; \
	grep -Eq '\), _SP_HCRI[0-9]+\(_t[0-9]+\); \}' "$$tmp/hstr.c" || { echo "infer-test: FAIL (an op-write's slow path in a cached loop reads every cached header again, not its receiver's)"; ok=0; }; \
	$(SPINEL) test/hash_one_class_value_unbox.rb -c --no-line-map -o "$$tmp/hcu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (hash_one_class_value_unbox: -c)"; ok=0; }; \
	awk '/^static inline void \*sp_poly_unbox_cls\(.*\)\{/,/^}/' "$$tmp/hcu.c" > "$$tmp/hcu_u.c"; \
	grep -Eq 'sp_poly_unbox_cls\(sp_StrPolyHash_get\(lv_h, (lv_B[0-9]*_[A-Za-z0-9_]*_key|\(lv_B[0-9]*_[A-Za-z0-9_]*_key \? sp_String_cstr\(lv_B[0-9]*_[A-Za-z0-9_]*_key\) : NULL\)|sp_strbuf_read\(lv_B[0-9]*_[A-Za-z0-9_]*_key\))\), 0,' "$$tmp/hcu.c" && grep -q 'v.cls_id==cls))return v.v.p;' "$$tmp/hcu_u.c" && ! grep -q 'sp_class_le' "$$tmp/hcu_u.c" || { echo "infer-test: FAIL (a one-class Hash's object read walks the class chain instead of checking the class id inline)"; ok=0; }; \
	$(SPINEL) test/block_param_walk_name_collision.rb -c --no-line-map -o "$$tmp/bpc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (block_param_walk_name_collision: -c)"; ok=0; }; \
	grep -q 'sp_Pt \* lv_B[0-9]*_[A-Za-z0-9_]*_pt = NULL;' "$$tmp/bpc.c" || { echo "infer-test: FAIL (a write to a local whose name hashes alike boxed an object walk's block parameter)"; ok=0; }; \
	$(SPINEL) test/obj_array_self_ref_walk.rb -c --no-line-map -o "$$tmp/osr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (obj_array_self_ref_walk: -c)"; ok=0; }; \
	grep -q 'sp_PtrArray \* iv_kids;' "$$tmp/osr.c" && grep -q 'sp_PtrArray \* lv_q = NULL;' "$$tmp/osr.c" && grep -q 'sp_PolyArray \* iv_items;' "$$tmp/osr.c" || { echo "infer-test: FAIL (a tree walk ending in each made an object Array polymorphic)"; ok=0; }; \
	$(SPINEL) test/boxed_recv_class_set_binding.rb -c --no-line-map -o "$$tmp/bcs.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (boxed_recv_class_set_binding: -c)"; ok=0; }; \
	grep -q 'sp_int sp_Seq_output(sp_Seq \*self, sp_int lv_col, sp_int lv_shift)' "$$tmp/bcs.c" || { echo "infer-test: FAIL (#8530 a call on a boxed receiver bound the parameters of a class it never holds)"; ok=0; }; \
	$(SPINEL) test/class_ancestor_tests_dynamic.rb -c --no-line-map -o "$$tmp/cat.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (class_ancestor_tests_dynamic: -c)"; ok=0; }; \
	awk '/^static int sp_class_le_mod\(/,/}$$/' "$$tmp/cat.c" > "$$tmp/cat_le.c"; \
	grep -q 'sp_class_tab_le(' "$$tmp/cat_le.c" && ! grep -q 'sp_class_ancestors(' "$$tmp/cat_le.c" || { echo "infer-test: FAIL (a module-aware class test builds the ancestors array)"; ok=0; }; \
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
	SPINEL_SPLIT_STRICT=1 $(SPINEL) --jobs=4 test/instance_method_capture_conditional.rb -o "$$tmp/splithm" >/dev/null 2>&1 && "$$tmp/splithm" >"$$tmp/splithm.out" 2>/dev/null && cmp -s "$$tmp/splithm.out" test/instance_method_capture_conditional.rb.expected || { echo "infer-test: FAIL (a split build does not find the method an UnboundMethod held in a variable is of)"; ok=0; }; \
	$(SPINEL) --int-overflow=promote test/infer/rational_quotient_promote.rb -o "$$tmp/ratquo" >/dev/null 2>&1 && [ "$$("$$tmp/ratquo" 2>&1 | tr '\n' ' ')" = "(9223372036854775808/3) (3/9223372036854775808) (18446744073709551614/1) (18446744073709551616/3) (0/1) (0/1) (1/1) (18446744073709551614/1) 9223372036854775809 (3/2) " ] || { echo "infer-test: FAIL (rational_quotient_promote: under --int-overflow=promote Kernel#Rational's quotient past sp_int is not the big Rational)"; ok=0; }; \
	$(SPINEL) --int-overflow=promote test/infer/rational_string_subclass_promote.rb -o "$$tmp/rssp" >/dev/null 2>&1 && [ "$$("$$tmp/rssp" 2>&1 | tr '\n' ' ')" = "(9223372036854775808/1) nil (1/3) " ] || { echo "infer-test: FAIL (Rational(x, exception: false) of a String subclass's text past an sp_int is not the big Rational under promote)"; ok=0; }; \
	$(SPINEL) --int-overflow=promote test/infer/shift_by_float_frozen_promote.rb -o "$$tmp/sbff" >/dev/null 2>&1 && "$$tmp/sbff" >"$$tmp/sbff.out" 2>&1 && [ "$$(tr '\n' ' ' <"$$tmp/sbff.out")" = "object no v yet object no v yet own nil 2 4 " ] || { echo "infer-test: FAIL (shift_by_float_frozen_promote: an Integer shifted by a Float is no Float)"; ok=0; }; \
	SP_TIMING=1 SPINEL_SPLIT_STRICT=1 $(SPINEL) --jobs=1 --split-parts=3 test/dispatch_override_param_list.rb -o "$$tmp/split1" >/dev/null 2>"$$tmp/split1.err" && grep -q "jobs=1 parts=3" "$$tmp/split1.err" && "$$tmp/split1" | cmp -s - test/dispatch_override_param_list.rb.expected || { echo "infer-test: FAIL (--split-parts with --jobs=1 does not cut the unit)"; exit 1; }; \
	SPINEL_SPLIT_STRICT=1 $(SPINEL) --int-overflow=promote --jobs=3 test/infer/split_build_overflow_mode.rb -o "$$tmp/splitov" >/dev/null 2>&1 && [ "$$("$$tmp/splitov" 2>&1 | tr '\n' ' ')" = "18446744073709551623 36893488147419103232 " ] || { echo "infer-test: FAIL (a split build's parts are not compiled in --int-overflow=promote)"; ok=0; }; \
	SPINEL_SPLIT_STRICT=1 $(SPINEL) --int-overflow=wrap --jobs=3 test/infer/split_build_overflow_mode.rb -o "$$tmp/splitov" >/dev/null 2>&1 && [ "$$("$$tmp/splitov" 2>&1 | tr '\n' ' ')" = "7 0 " ] || { echo "infer-test: FAIL (a split build's parts are not compiled in --int-overflow=wrap)"; ok=0; }; \
	SPINEL_SPLIT_STRICT=1 $(SPINEL) --jobs=3 test/infer/split_build_sdk_decls.rb -o "$$tmp/splitsdk" >/dev/null 2>&1 && [ "$$("$$tmp/splitsdk" 2>&1)" = "42" ] || { echo "infer-test: FAIL (a split build refuses an empty declaration, or a struct whose ; follows a #pragma line, as the macOS 27 SDK headers hold)"; ok=0; }; \
	SPINEL_SPLIT_STRICT=1 $(SPINEL) --jobs=3 test/infer/split_build_long_names.rb -o "$$tmp/splitln" >/dev/null 2>&1 && [ "$$("$$tmp/splitln" 2>&1)" = "42" ] || { echo "infer-test: FAIL (a split build declines a C name of 128 bytes or more: a function, prototype, variable or pointer to function, or a Ruby method's)"; ok=0; }; \
	SPINEL_SPLIT_STRICT=1 $(SPINEL) --jobs=3 test/dedit_unresolved_call_typed_slot.rb -o "$$tmp/splitde" >/dev/null 2>&1 && "$$tmp/splitde" > "$$tmp/splitde.out" && cmp -s "$$tmp/splitde.out" test/dedit_unresolved_call_typed_slot.rb.expected || { echo "infer-test: FAIL (a split build of a program that edits visibility at run time: a part that looks a name up takes the size of sp_dedit_names, declared there without one)"; ok=0; }; \
	SPINEL_INCREMENTAL_STRICT=1 SPINEL_CACHE_DIR="$$tmp/inc_ln" $(SPINEL) --incremental test/infer/split_build_long_names.rb -o "$$tmp/splitlni" >/dev/null 2>&1 && [ "$$("$$tmp/splitlni" 2>&1)" = "42" ] || { echo "infer-test: FAIL (an --incremental build declines a C name of 128 bytes or more)"; ok=0; }; \
	SPINEL_SPLIT_STRICT=1 SPINEL_KEEP_SPLIT=1 $(SPINEL) --jobs=2 test/dispatch_override_param_list.rb -o "$$tmp/splitm" >/dev/null 2>"$$tmp/splitm.err"; d=$$(sed -n 's/^spinel: split kept at //p' "$$tmp/splitm.err"); \
	{ [ -n "$$d" ] && cat "$$d"/sp_sys_h*.h | grep -q '^# [0-9][0-9]* ".*" 3' && grep -q '^# [0-9][0-9]* "test/dispatch_override_param_list.rb"$$' "$$d"/sp_part*.c; } || { echo "infer-test: FAIL (#8579 a split build's parts lost the line markers: system headers and the .rb are unmarked)"; ok=0; }; \
	! grep -q 'Wnullability-completeness' "$$tmp/splitm.err" || { echo "infer-test: FAIL (#8579 a split build's system headers share a file with the program, and Apple clang warns -Wnullability-completeness on its pointers)"; ok=0; }; \
	{ [ -n "$$d" ] && grep -q 'SP_CSPLIT_HIDDEN' "$$d/sp_split.h"; } || { echo "infer-test: FAIL (split header does not mark promoted static symbols hidden)"; ok=0; }; \
	case "$$d" in /tmp/spinel_split_*) rm -rf "$$d";; esac; \
	SPINEL_INCREMENTAL_STRICT=1 SPINEL_CACHE_DIR="$$tmp/inc_vis" $(SPINEL) --incremental test/dispatch_override_param_list.rb -o "$$tmp/splitinc" >/dev/null 2>&1 && "$$tmp/splitinc" | cmp -s - test/dispatch_override_param_list.rb.expected || { echo "infer-test: FAIL (--incremental build of split visibility test)"; ok=0; }; \
	case "$$(uname -s)" in \
	  MINGW*|MSYS*|CYGWIN*) ;; \
	  Darwin) if command -v nm >/dev/null 2>&1; then \
	    { nm -g "$$tmp/split" >"$$tmp/split.sym" && ! grep -Eq ' (_?sp_[A-F][1-7]_|_?_fzl_)' "$$tmp/split.sym"; } || { echo "infer-test: FAIL (--jobs split exported promoted static symbols)"; ok=0; }; \
	    { nm -g "$$tmp/splitinc" >"$$tmp/splitinc.sym" && ! grep -Eq ' (_?sp_[A-F][1-7]_|_?_fzl_)' "$$tmp/splitinc.sym"; } || { echo "infer-test: FAIL (--incremental split exported promoted static symbols)"; ok=0; }; \
	  fi ;; \
	  *) if command -v readelf >/dev/null 2>&1; then \
	    readelf -sW "$$tmp/split" >"$$tmp/split.sym" && awk '$$5 == "GLOBAL" && $$6 == "DEFAULT" && $$7 != "UND" && $$8 ~ /^(sp_[A-F][1-7]_|_fzl_)/ { bad=1 } END { exit bad+0 }' "$$tmp/split.sym" || { echo "infer-test: FAIL (--jobs split exported promoted static symbols)"; ok=0; }; \
	    readelf -sW "$$tmp/splitinc" >"$$tmp/splitinc.sym" && awk '$$5 == "GLOBAL" && $$6 == "DEFAULT" && $$7 != "UND" && $$8 ~ /^(sp_[A-F][1-7]_|_fzl_)/ { bad=1 } END { exit bad+0 }' "$$tmp/splitinc.sym" || { echo "infer-test: FAIL (--incremental split exported promoted static symbols)"; ok=0; }; \
	  fi ;; \
	esac; \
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
	$(SPINEL) test/infer/enum_omitted_nil_default.rb -c --no-line-map -o "$$tmp/eond.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (enum_omitted_nil_default: -c)"; ok=0; }; \
	grep -q '^static inline sp_int sp_first_above(sp_IntArray \* lv_a, sp_int lv_t) {' "$$tmp/eond.c" && grep -q 'sp_oint lv__y[0-9]*_found' "$$tmp/eond.c" && ! grep -q 'no_false' "$$tmp/eond.c" || { echo "infer-test: FAIL (find or max_by without its optional argument kept the arm that argument takes: a boxed find, a __no_false call)"; ok=0; }; \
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
	grep -Eq 'sp_strbuf_read\(_t|\? sp_String_cstr\(_t' "$$tmp/rro.c" || { echo "infer-test: FAIL (a read-only reader read still copies the whole String)"; ok=0; }; \
	[ "$$(grep -c 'sp_str_concat(sp_String_cstr' "$$tmp/rro.c")" -le 2 ] || { echo "infer-test: FAIL (a read-only reader read copies where it need not)"; ok=0; }; \
	$(SPINEL) test/setbyte_handle_in_place.rb -c --no-line-map -o "$$tmp/sbh.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (setbyte_handle_in_place: -c)"; ok=0; }; \
	grep -qE 'sp_str_setbyte_cow\(_p|sp_String_setbyte\(' "$$tmp/sbh.c" || { echo "infer-test: FAIL (setbyte on a handle still reads the whole String out)"; ok=0; }; \
	awk '/while \\(\\(lv_i < 16LL\\)\\)/{f=1} f{print} f&&/^  }/{exit}' "$$tmp/sbh.c" | grep -q 'sp_str_concat' && { echo "infer-test: FAIL (a setbyte loop copies the String per write)"; ok=0; }; \
	$(SPINEL) test/renarrow_resets_return.rb -c --no-line-map -o "$$tmp/rrr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (renarrow_resets_return: -c)"; ok=0; }; \
	grep -q 'sp_int sp_Rng_next_u32(' "$$tmp/rrr.c" || { echo "infer-test: FAIL (a self-referential ivar through a return stayed boxed)"; ok=0; }; \
	grep -q 'sp_float sp_Rng_uniform(' "$$tmp/rrr.c" || { echo "infer-test: FAIL (the Float built from it stayed boxed)"; ok=0; }; \
	$(SPINEL) test/infer/io_buffer_get_value_unbound_offset.rb -c --no-line-map -o "$$tmp/gvu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (io_buffer_get_value_unbound_offset: -c)"; ok=0; }; \
	grep -q 'sp_int sp_Machine_twice(sp_Machine \*self, sp_int lv_x) {' "$$tmp/gvu.c" && grep -q 'sp_int sp_Machine_step(sp_Machine \*self, sp_int lv_a) {' "$$tmp/gvu.c" || { echo "infer-test: FAIL (a get_value read before its offset was bound boxed a call cycle)"; ok=0; }; \
	if [ -z "$(filter 32,$(SPINEL_INT_BITS))" ]; then \
	  $(SPINEL) test/io_buffer_get_value_s64_word.rb -c --no-line-map -o "$$tmp/s64w.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (io_buffer_get_value_s64_word: -c)"; ok=0; }; \
	  grep -qE '^static [^(]* sp_int sp_s_at\(' "$$tmp/s64w.c" && grep -qE '^static [^(]* sp_int sp_max_s\(' "$$tmp/s64w.c" && ! grep -qE 'sp_IOBuffer_get_x\([^,]*, 1[13],' "$$tmp/s64w.c" || { echo "infer-test: FAIL (an IO::Buffer :s64/:S64 read, a machine word, read boxed)"; ok=0; }; \
	  grep -qE 'return sp_IOBuffer_load_i\(lv_b, 11, ' "$$tmp/s64w.c" && grep -qE 'return sp_IOBuffer_load_i\(lv_b, 13, ' "$$tmp/s64w.c" && ! grep -qE 'sp_IOBuffer_get_i\([^,]*, 1[13],' "$$tmp/s64w.c" || { echo "infer-test: FAIL (an IO::Buffer :s64/:S64 read is not the inline load)"; ok=0; }; \
	  grep -qE '^static [^(]* sp_RbVal sp_u_at\(' "$$tmp/s64w.c" || { echo "infer-test: FAIL (an IO::Buffer :u64 read, which can be past the word, no longer reads boxed)"; ok=0; }; \
	fi; \
	$(SPINEL) test/index_opassign_fused.rb -c --no-line-map -o "$$tmp/iof.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (index_opassign_fused: -c)"; ok=0; }; \
	grep -qE 'sp_IntArray \* _t[0-9]+ = lv_counts; .*(->frozen && \(unsigned long long\)|\(unsigned long long\)_t[0-9]+ < \(unsigned long long\)_hcwn?[0-9_]+\))' "$$tmp/iof.c" || { echo "infer-test: FAIL (an Integer slot's op-assign still reads and writes through two bounds checks)"; ok=0; }; \
	grep -qE 'sp_FloatArray \* _t[0-9]+ = lv_zsum; .*(->frozen && \(unsigned long long\)|\(unsigned long long\)_t[0-9]+ < \(unsigned long long\)_hcwn?[0-9_]+\))' "$$tmp/iof.c" || { echo "infer-test: FAIL (a Float slot's op-assign with a typed-array RHS is not folded in place)"; ok=0; }; \
	grep -E 'sp_IntArray \* _t[0-9]+ = lv_g;' "$$tmp/iof.c" | grep -q -- '->frozen &&' && { echo "infer-test: FAIL (an op-assign whose RHS runs code was folded through an element pointer)"; ok=0; }; \
	grep -q 'sp_IntArray \* _t\([0-9][0-9]*\) = self->iv_a; SP_GC_ROOT(_t\1)' "$$tmp/iof.c" || { echo "infer-test: FAIL (an op-assign's receiver is unrooted while a key that can reassign it runs)"; ok=0; }; \
	$(SPINEL) test/ivar_index_opassign_builtin_key.rb -c --no-line-map -o "$$tmp/iobk.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ivar_index_opassign_builtin_key: -c)"; ok=0; }; \
	awk '/^[a-z].* sp_(Hist_by_buffer|Hist_by_string|Hist_by_number|by_reader)\(.*\{$$/,/^}/' "$$tmp/iobk.c" | grep -qE '_t[0-9]+ = (self|\(lv_h\))->iv_(hz|cnt); (SP_GC_ROOT\(|_gcf\.v\[[0-9]+\] = SP_GC_SLOT_PTR\()' && { echo "infer-test: FAIL (an ivar's or a reader's op-assign receiver is rooted per pass beside a key that only reads)"; ok=0; }; \
	awk '/^[a-z].* sp_Hist_by_value\(.*\{$$/,/^}/' "$$tmp/iobk.c" | grep -qE 'SP_GC_ENTRY_PTR\(_t[0-9]+\)|SP_GC_ROOT\(_t[0-9]+\)|SP_GC_SLOT_PTR\(_t[0-9]+\)' || { echo "infer-test: FAIL (a value-form op-assign's receiver is unrooted while the parent expression's call can replace it)"; ok=0; }; \
	$(SPINEL) test/ivar_index_opassign_reopened_key.rb -c --no-line-map -o "$$tmp/iork.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ivar_index_opassign_reopened_key: -c)"; ok=0; }; \
	test "$$(grep -cE '_t[0-9]+ = (self|\(lv_h\))->iv_hz; SP_GC_ROOT' "$$tmp/iork.c")" -ge 5 || { echo "infer-test: FAIL (an op-assign's receiver lost its root beside a key whose builtin name the program redefines)"; ok=0; }; \
	$(SPINEL) test/float_opassign_nil_marked.rb -c --no-line-map -o "$$tmp/fonm.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (float_opassign_nil_marked: -c)"; ok=0; }; \
	awk '/^[a-z].* sp_zero_then_add\(.*\{$$/,/^}/' "$$tmp/fonm.c" | grep -qE 'SP_LIKELY\(\(unsigned long long\)_t[0-9]+ < \(unsigned long long\)_hcwn[0-9_]+\)' || { echo "infer-test: FAIL (a Float op-assign in a cached loop is not folded below the nil-free length of an array analyze marks as able to hold nil)"; ok=0; }; \
	awk '/^[a-z].* sp_tail_mul\(.*\{$$/,/^}/' "$$tmp/fonm.c" | grep -qE '!SP_MAY_NIL\(_t[0-9]+\) && ' || { echo "infer-test: FAIL (a Float op-assign outside a cached loop is not folded for an array analyze marks as able to hold nil)"; ok=0; }; \
	$(SPINEL) test/loop_array_header_cache.rb -c --no-line-map -o "$$tmp/lahc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (loop_array_header_cache: -c)"; ok=0; }; \
	grep -qE '^#define _SP_HCR[0-9]+\(\) .*lv_bins.*lv_counts.*lv_vals.*lv_sums' "$$tmp/lahc.c" || { echo "infer-test: FAIL (a loop that only indexes typed arrays still reads their headers at every access)"; ok=0; }; \
	grep -E '^#define _SP_HCR' "$$tmp/lahc.c" | grep -q -w 'lv_cur' && { echo "infer-test: FAIL (an array local the loop reassigns was read through a cached header)"; ok=0; }; \
	grep -E '^#define _SP_HCR' "$$tmp/lahc.c" | grep -q -w 'self->iv_v' && { echo "infer-test: FAIL (an ivar the loop writes was read through a cached header)"; ok=0; }; \
	$(SPINEL) test/array_push_header_cache.rb -c --no-line-map -o "$$tmp/aphc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_push_header_cache: -c)"; ok=0; }; \
	awk '/^[a-z].* sp_score\(.*\{$$/,/^}/' "$$tmp/aphc.c" | grep -qE 'sp_IntArray_push\(lv_cf, lv_t\); _SP_HCRI[0-9]+\(lv_cf\);' || { echo "infer-test: FAIL (a push in a loop drops the cached headers of the arrays the loop reads)"; ok=0; }; \
	awk '/^[a-z].* sp_bfs\(.*\{$$/,/^}/' "$$tmp/aphc.c" | grep -qE '_SP_HCRI[0-9]+\(lv_q\);' && awk '/^[a-z].* sp_bfs\(.*\{$$/,/^}/' "$$tmp/aphc.c" | grep -qE '_hcd[0-9]+_[0-9]+\[lv_i\]' || { echo "infer-test: FAIL (a queue loop that pushes onto the array it walks is not cached, or does not read its header again after the push)"; ok=0; }; \
	awk '/^[a-z].* sp_paren_split\(.*\{$$/,/^}/' "$$tmp/aphc.c" | grep -qE '_SP_HCRI[0-9]+\(lv_evens\);' && awk '/^[a-z].* sp_paren_split\(.*\{$$/,/^}/' "$$tmp/aphc.c" | grep -qE '_SP_HCRI[0-9]+\(lv_odds\);' || { echo "infer-test: FAIL (a parenthesized push in a cached loop does not read its header again)"; ok=0; }; \
	for f in value_if value_ternary two_values; do awk "/^[a-z].* sp_$$f\\(.*\\{\$$/,/^}/" "$$tmp/aphc.c" | grep -q '^#define _SP_HCR' && { echo "infer-test: FAIL (a push whose value is read, or of two values, was cached: $$f)"; ok=0; }; done; \
	grep -qE '^#define _SP_HCR[0-9]+\(\) .*lv_qv.*lv_qk.*lv_qs' "$$tmp/lahc.c" || { echo "infer-test: FAIL (a class test on a scalar kept a loop from caching its arrays' headers)"; ok=0; }; \
	$(SPINEL) test/range_step_header_cache.rb -c --no-line-map -o "$$tmp/rshc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (range_step_header_cache: -c)"; ok=0; }; \
	awk '/^[a-z].* sp_sieve\(.*\{$$/,/^}/' "$$tmp/rshc.c" | grep -qE '_hcd[0-9]+_[0-9]+\[_t[0-9]+\] = _t[0-9]+; else sp_IntArray_set\(lv_primes' || { echo "infer-test: FAIL (an Integer Range's step(k) { } still reads its array's header at every store, and the upto around it lost its cache)"; ok=0; }; \
	awk '/^[a-z].* sp_swaps\(.*\{$$/,/^}/' "$$tmp/rshc.c" | grep -q '^#define _SP_HCR' && { echo "infer-test: FAIL (a step loop that reassigns its array local read it through a cached header)"; ok=0; }; \
	$(SPINEL) test/loop_string_getbyte_unheld.rb -c --no-line-map -o "$$tmp/lsgu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (loop_string_getbyte_unheld: -c)"; ok=0; }; \
	for f in total edges uncached; do awk "/^[a-z].* sp_$$f\\(.*\\{\$$/,/^}/" "$$tmp/lsgu.c" | grep -qE 'getbyte_opt\((sp_String_cstr|sp_strbuf_read)\(lv_rows\), ' || { echo "infer-test: FAIL (String#getbyte with an arithmetic index does not read its receiver where the call needs it: $$f)"; ok=0; }; done; \
	awk '/^[a-z].* sp_(total|edges|uncached)\(.*\{$$/,/^}/' "$$tmp/lsgu.c" | grep -qE 'SP_GC_ROOT\(_t|SP_GC_SLOT_PTR\(_t' && { echo "infer-test: FAIL (String#getbyte with an arithmetic index fetches and roots its receiver's bytes ahead of the index)"; ok=0; }; \
	awk '/^[a-z].* sp_built\(.*\{$$/,/^}/' "$$tmp/lsgu.c" | grep -qE 'sp_int _t([0-9]+) = [^;]*; sp_str_getbyte_opt\((sp_String_cstr|sp_strbuf_read)\(lv_rows\), _t\1\)' || { echo "infer-test: FAIL (String#getbyte with an index that allocates does not run the index ahead of the receiver's read)"; ok=0; }; \
	$(SPINEL) test/begin_while_locals_not_volatile.rb -c --no-line-map -o "$$tmp/bwv.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (begin_while_locals_not_volatile: -c)"; ok=0; }; \
	grep -qE 'volatile .* lv_(sum|v|f|n) ' "$$tmp/bwv.c" && { echo "infer-test: FAIL (a local a handler-less begin ... end while writes was declared volatile)"; ok=0; }; \
	grep -qE 'volatile sp_int lv_x ' "$$tmp/bwv.c" || { echo "infer-test: FAIL (a local a begin with a rescue writes lost its volatile)"; ok=0; }; \
	$(SPINEL) test/poly_user_relop_no_coerce.rb -c --no-line-map -o "$$tmp/urn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (poly_user_relop_no_coerce: -c)"; ok=0; }; \
	grep -q 'SP_INSTALL_HOOK(sp_user_binop_hook, sp_user_binop_dispatch);' "$$tmp/urn.c" || { echo "infer-test: FAIL (a class ordering itself with < and no coerce has no binop table for a boxed comparison)"; ok=0; }; \
	$(SPINEL) test/loop_bounded_index_read.rb -c --no-line-map -o "$$tmp/lbi.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (loop_bounded_index_read: -c)"; ok=0; }; \
	grep -qE '_hcd[0-9]+_[0-9]+\[lv_i\]' "$$tmp/lbi.c" && grep -qE '_hcd[0-9]+_[0-9]+\[lv_j\]' "$$tmp/lbi.c" || { echo "infer-test: FAIL (a read bounded by its loop's own i < a.length test still tests its index)"; ok=0; }; \
	grep -qE '_hcd[0-9]+_[0-9]+\[lv_(m|q|r|w|x|y|z)\]' "$$tmp/lbi.c" && { echo "infer-test: FAIL (a read whose index the loop does not keep in range lost its bounds test)"; ok=0; }; \
	grep -qE 'while \((\(\{ .*; )?\(lv_i < _hcl[0-9]+_[0-9]+\)' "$$tmp/lbi.c" || { echo "infer-test: FAIL (a loop that reads a[i] untested does not test i against the cached length)"; ok=0; }; \
	$(SPINEL) test/hc_user_call_quiet.rb -c --no-line-map -o "$$tmp/ucq.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (hc_user_call_quiet: -c)"; ok=0; }; \
	awk '/^[a-z].* sp_best\(.*\{$$/,/^}/' "$$tmp/ucq.c" | grep -qE '_hcd[0-9]+_[0-9]+\[lv_i\]' && awk '/^[a-z].* sp_best\(.*\{$$/,/^}/' "$$tmp/ucq.c" | grep -q 'lv_v = sp_leaf(' || { echo "infer-test: FAIL (a loop that calls a method which only reads and computes lost its cached headers)"; ok=0; }; \
	$(SPINEL) test/gc_root_elide_ptr_param.rb -c --no-line-map -o "$$tmp/grp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (gc_root_elide_ptr_param: -c)"; ok=0; }; \
	awk '/^[a-z].* sp_weight\(.*\{$$/,/^}/' "$$tmp/grp.c" | grep -q 'return' && ! awk '/^[a-z].* sp_weight\(.*\{$$/,/^}/' "$$tmp/grp.c" | grep -q '_gcf' || { echo "infer-test: FAIL (a method whose body cannot collect still builds a GC frame for its Array parameter)"; ok=0; }; \
	awk '/^[a-z].* sp_rb_at\(.*\{$$/,/^}/' "$$tmp/grp.c" | grep -q 'SP_GC_ENTRY_PTR(lv_a)' || { echo "infer-test: FAIL (a parameter read ahead of an allocating argument in one call lost its root)"; ok=0; }; \
	$(SPINEL) test/each_cached_elem_in_place.rb -c --no-line-map -o "$$tmp/ecp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (each_cached_elem_in_place: -c)"; ok=0; }; \
	awk '/^[a-z].* sp_rb_fill_hist\(.*\{$$/,/^}/' "$$tmp/ecp.c" | grep -qE '_k = _hcd[0-9]+_[0-9]+\[_t[0-9]+\];' || { echo "infer-test: FAIL (an Integer array's each in a cached loop tests each element against its nil-free length)"; ok=0; }; \
	awk '/^[a-z].* sp_dot_rows\(.*\{$$/,/^}/' "$$tmp/ecp.c" | grep -qE '_w = _hcd[0-9]+_[0-9]+\[_t[0-9]+\];' || { echo "infer-test: FAIL (a Float array's each in a cached loop tests each element against its nil-free length)"; ok=0; }; \
	$(SPINEL) test/gc_root_elide_two_ptr_params.rb -c --no-line-map -o "$$tmp/grp2.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (gc_root_elide_two_ptr_params: -c)"; ok=0; }; \
	awk '/^[a-z].* sp_lml\(.*\{$$/,/^}/' "$$tmp/grp2.c" | grep -q 'return' && ! awk '/^[a-z].* sp_lml\(.*\{$$/,/^}/' "$$tmp/grp2.c" | grep -q '_gcf' || { echo "infer-test: FAIL (a method that reads two Array parameters and cannot collect still builds a GC frame)"; ok=0; }; \
	awk '/^[a-z].* sp_lmlb\(.*\{$$/,/^}/' "$$tmp/grp2.c" | grep -q 'return' && ! awk '/^[a-z].* sp_lmlb\(.*\{$$/,/^}/' "$$tmp/grp2.c" | grep -q '_gcf' || { echo "infer-test: FAIL (a block parameter's root ahead of two Array parameters' kept their GC frame)"; ok=0; }; \
	awk '/^[a-z].* sp_mix\(.*\{$$/,/^}/' "$$tmp/grp2.c" | grep -q 'SP_GC_ENTRY_PTR(lv_a)' && awk '/^[a-z].* sp_mix\(.*\{$$/,/^}/' "$$tmp/grp2.c" | grep -q 'SP_GC_ENTRY_PTR(lv_b)' || { echo "infer-test: FAIL (two Array parameters read ahead of an allocating argument lost a root)"; ok=0; }; \
	$(SPINEL) test/hc_user_call_grows.rb -c --no-line-map -o "$$tmp/ucg.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (hc_user_call_grows: -c)"; ok=0; }; \
	awk '/^[a-z].* sp_rb_read_while_shrinking\(.*\{$$/,/^}/' "$$tmp/ucg.c" | grep -q 'sp_shrink(lv_a)' && ! awk '/^[a-z].* sp_rb_read_while_shrinking\(.*\{$$/,/^}/' "$$tmp/ucg.c" | grep -q '_hcd' || { echo "infer-test: FAIL (a loop that calls a method which may change an array keeps cached headers: the region takes only quiet methods)"; ok=0; }; \
	$(SPINEL) test/hc_user_call_proofs.rb -c --no-line-map -o "$$tmp/ucp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (hc_user_call_proofs: -c)"; ok=0; }; \
	awk '/^[a-z].* sp_rb_read_after_cut\(.*\{$$/,/^}/' "$$tmp/ucp.c" | grep -q 'sp_cut(' && ! awk '/^[a-z].* sp_rb_read_after_cut\(.*\{$$/,/^}/' "$$tmp/ucp.c" | grep -qE '_hcd[0-9]+_[0-9]+\[lv_i\]' || { echo "infer-test: FAIL (a loop read a[i] untested past a call to a method that can cut the array)"; ok=0; }; \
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
	for f in isum wsum byte_total; do awk "/^[a-z].* sp_$$f\\(.*\\{\$$/,/^}$$/" "$$tmp/icp.c" | grep -q 'sp_chunk_run_end(' || { echo "infer-test: FAIL (a block loop the region holds polls at each pass, not once per run: $$f)"; ok=0; }; done; \
	awk '/^[a-z].* sp_lens\(.*\{$$/,/^}/' "$$tmp/icp.c" | grep -q 'sp_chunk_run_end(' && { echo "infer-test: FAIL (a block loop whose pass counts a String's characters runs 1024 of them between polls)"; ok=0; }; \
	awk '/^[a-z].* sp_(rb_)?fill\(.*\{$$/,/^}/' "$$tmp/icp.c" | grep -q 'SP_CHUNK_FITS(' || { echo "infer-test: FAIL (a times whose block stores into an array has no plain loop, though no store grows its count)"; ok=0; }; \
	awk '/^[a-z].* sp_(rb_)?copy\(.*\{$$/,/^}$$/' "$$tmp/icp.c" | grep -q 'sp_chunk_run_end(' || { echo "infer-test: FAIL (an each_with_index whose block stores into an array polls at each pass)"; ok=0; }; \
	awk '/^[a-z].* sp_(rb_)?copy\(.*\{$$/,/^}$$/' "$$tmp/icp.c" | grep -q 'SP_CHUNK_FITS(' && { echo "infer-test: FAIL (an each_with_index whose block stores into an array runs a plain loop with no poll, though the store may grow the length it walks)"; ok=0; }; \
	awk '/^[a-z].* sp_until_zero\(.*\{$$/,/^}/' "$$tmp/icp.c" | grep -q 'sp_chunk_run_end(' || { echo "infer-test: FAIL (a block loop whose pass may raise polls at each pass, so a raise mid-run is not tested)"; ok=0; }; \
	$(SPINEL) test/range_each_chunked_polls.rb -c --no-line-map -o "$$tmp/rcp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (range_each_chunked_polls: -c)"; ok=0; }; \
	for f in rsum revens rfill runtil_zero; do awk "/^[a-z].* sp_$$f\\(.*\\{\$$/,/^}/" "$$tmp/rcp.c" | grep -q 'sp_chunk_run_end(' || { echo "infer-test: FAIL (an Integer Range's each in a block loop's region polls at each pass, not once per run: $$f)"; ok=0; }; done; \
	awk '/^[a-z].* sp_rfill\(.*\{$$/,/^}/' "$$tmp/rcp.c" | grep -q 'SP_CHUNK_FITS(' || { echo "infer-test: FAIL (a Range's each whose block stores into an array has no plain loop, though no store moves the Range's end)"; ok=0; }; \
	$(SPINEL) test/int_walks_chunked_polls.rb -c --no-line-map -o "$$tmp/iwc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (int_walks_chunked_polls: -c)"; ok=0; }; \
	for f in isum lsum pcount usum dsum ssum ievens ufill iuntil_zero; do awk "/^[a-z].* sp_$$f\\(.*\\{\$$/,/^}/" "$$tmp/iwc.c" | grep -q 'sp_chunk_run_end(' || { echo "infer-test: FAIL (an inclusive Range's each, upto, downto or a Range's step in a block loop's region polls at each pass, not once per run: $$f)"; ok=0; }; done; \
	awk '/^[a-z].* sp_ufill\(.*\{$$/,/^}/' "$$tmp/iwc.c" | grep -q 'SP_CHUNK_FITS(' || { echo "infer-test: FAIL (an upto whose block stores into an array has no plain loop, though no store moves its limit)"; ok=0; }; \
	$(SPINEL) test/range_local_other_scope_param.rb -c --no-line-map -o "$$tmp/rlo.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (range_local_other_scope_param: -c)"; ok=0; }; \
	awk '/^[a-z].* sp_walk_lit\(.*\{$$/,/^}/' "$$tmp/rlo.c" | grep -q 'sp_chunk_run_end(' || { echo "infer-test: FAIL (another method's parameter of the same name keeps a Range local from reading as its literal: its each polls at each pass)"; ok=0; }; \
	awk '/^[a-z].* sp_take_lit\(.*\{$$/,/^}/' "$$tmp/rlo.c" | grep -q 'sp_range_first_n(' || { echo "infer-test: FAIL (another method's parameter of the same name keeps a Range local from reading as its literal: its take leaves the literal's prefix)"; ok=0; }; \
	grep -q '/\*@CP' "$$tmp/icp.c" "$$tmp/lcr.c" "$$tmp/lcw.c" "$$tmp/rcp.c" "$$tmp/iwc.c" "$$tmp/rlo.c" && { echo "infer-test: FAIL (a block loop's poll marks were left in the C)"; ok=0; }; \
	$(SPINEL) test/iter_chunked_polls.rb -c -o "$$tmp/icl.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (iter_chunked_polls: -c with the line map)"; ok=0; }; \
	for f in isum wsum byte_total; do awk "/^[a-z].* sp_$$f\\(.*\\{\$$/,/^}$$/" "$$tmp/icl.c" | grep -q 'sp_chunk_run_end(' || { echo "infer-test: FAIL (with the line map's #line directives in its body, a block loop polls at each pass: $$f)"; ok=0; }; done; \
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
	$(SPINEL) test/times_len_index_read.rb -c --no-line-map -o "$$tmp/tli.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (times_len_index_read: -c)"; ok=0; }; \
	for v in 'int lv_B[0-9]*_p[0-9]*sum_len_[0-9]*_k' 'int lv_B[0-9]*_p[0-9]*sum_size_local_[0-9]*_v' 'float lv_B[0-9]*_p[0-9]*scale_floats_[0-9]*_x' 'int lv_B[0-9]*_p[0-9]*skip_one_[0-9]*_w' 'int lv_B[0-9]*_p[0-9]*grow_each_[0-9]*_g'; do \
	  grep -q "^    sp_$$v = " "$$tmp/tli.c" || { echo "infer-test: FAIL (an element a.length.times reads at its count is still nil-capable: $$v)"; ok=0; }; done; \
	for v in 'shrinking_[0-9]*_x' 'shrinking_call_[0-9]*_y' 'moved_[0-9]*_z' 'stale_length_[0-9]*_q' 'with_gap_[0-9]*_h'; do \
	  grep -q "^    sp_oint lv_B[0-9]*_p[0-9]*$$v = " "$$tmp/tli.c" || { echo "infer-test: FAIL (a read a.length.times may not keep in range lost its nil: $$v)"; ok=0; }; done; \
	$(SPINEL) test/times_len_inner_loop.rb -c --no-line-map -o "$$tmp/tlo.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (times_len_inner_loop: -c)"; ok=0; }; \
	for f in fill weigh first_over; do \
	  body=$$(awk "/^[a-z].* sp_(rb_)?$$f\\(.*\\{\$$/,/^}/" "$$tmp/tlo.c"); \
	  [ "$$(printf '%s\n' "$$body" | grep -c 'SP_SAFEPOINT_POLL')" = 1 ] || { echo "infer-test: FAIL (an inner a.length.times polls at each pass: $$f)"; ok=0; }; \
	  printf '%s\n' "$$body" | grep -qE '_hcd[0-9]+_[0-9]+\[lv_B[0-9]+_[A-Za-z0-9_]*_e\]' || { echo "infer-test: FAIL (an inner a.length.times still tests a[e]: $$f)"; ok=0; }; done; \
	for f in popping shifted pairs; do \
	  body=$$(awk "/^[a-z].* sp_(rb_)?$$f\\(.*\\{\$$/,/^}/" "$$tmp/tlo.c"); \
	  [ "$$(printf '%s\n' "$$body" | grep -c 'SP_SAFEPOINT_POLL')" -ge 2 ] || { echo "infer-test: FAIL (an inner a.length.times that may shrink a, moves e or holds a block left its poll: $$f)"; ok=0; }; \
	  printf '%s\n' "$$body" | grep -qE '_hcd[0-9]+_[0-9]+\[lv_B[0-9]+_[A-Za-z0-9_]*_e\]' && { echo "infer-test: FAIL (an inner a.length.times that may shrink a or moves e reads a[e] untested: $$f)"; ok=0; }; done; \
	$(SPINEL) test/array_new_fill_sized.rb -c --no-line-map -o "$$tmp/anf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_new_fill_sized: -c)"; ok=0; }; \
	grep -q 'sp_IntArray_new_fill(' "$$tmp/anf.c" && grep -q 'sp_FloatArray_new_fill(' "$$tmp/anf.c" || { echo "infer-test: FAIL (Array.new(n, v) on an Integer or Float array grows by n pushes instead of allocating n)"; ok=0; }; \
	$(SPINEL) test/reader_operands_pure_read.rb -c --no-line-map -o "$$tmp/rop.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (reader_operands_pure_read: -c)"; ok=0; }; \
	awk '/^[a-z].* sp_total\(/,/^}/' "$$tmp/rop.c" | grep -qE 'SP_GC_ROOT\(_t|SP_GC_SLOT_PTR\(_t' && { echo "infer-test: FAIL (operands that are all pure reads were bound to rooted temps)"; ok=0; }; \
	grep -qE 'sp_IntArray \* _t[0-9]+ = sp_Loud_vals\(\(sp_Loud \*\)lv_B[0-9]*_[A-Za-z0-9_]*_l\); (SP_GC_ROOT\(|_gcf\.v\[[0-9]+\] = SP_GC_SLOT_PTR\()' "$$tmp/rop.c" || { echo "infer-test: FAIL (a def overriding a reader was taken for a pure field read)"; ok=0; }; \
	grep -qE '= \(lv_B[0-9]*_[A-Za-z0-9_]*_h\)->iv_data; (SP_GC_ROOT\(|_gcf\.v\[[0-9]+\] = SP_GC_SLOT_PTR\()_t' "$$tmp/rop.c" || { echo "infer-test: FAIL (a reader next to a call that reassigns it lost its ordering)"; ok=0; }; \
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
	$(SPINEL) test/dispatch_fact_arms.rb -c --no-line-map -o "$$tmp/dfa.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (dispatch_fact_arms: -c)"; ok=0; }; \
	grep -qE -- '->cls_id\) \{ case [0-9]+: \{ _t[0-9]+ = sp_Bcf_score\([^}]*\} case [0-9]+: \{ _t[0-9]+ = sp_TLearner_score\(' "$$tmp/dfa.c" || { echo "infer-test: FAIL (a dispatch on a base-held object took an arm for the base, whose objects never reach it)"; ok=0; }; \
	grep -qE -- '->cls_id\) \{ case [0-9]+: \{ _t[0-9]+ = sp_Late_score\([^}]*\} default: sp_cold_path\(\); (switch \(|\{ sp_Model \*_t[0-9]+ = \(sp_Model \*\)\([^)]*\); sp_int _t[0-9]+ = sp_pd_)' "$$tmp/dfa.c" || { echo "infer-test: FAIL (a dispatch whose one reaching class has its arm kept the other classes' arms on its hot path)"; ok=0; }; \
	grep -qE -- '->cls_id\) \{ case [0-9]+: \{ _t[0-9]+ = sp_Model_score\([^}]*\} case [0-9]+: \{ _t[0-9]+ = sp_Bcf_score\([^}]*\} case [0-9]+: \{ _t[0-9]+ = sp_Bcf__sg' "$$tmp/dfa.c" || { echo "infer-test: FAIL (a dispatch the base's own objects reach lost the base's arm, or kept a class that never reaches it)"; ok=0; }; \
	$(SPINEL) test/typed_dispatch_cold_shared.rb -c --no-line-map -o "$$tmp/tdc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (typed_dispatch_cold_shared: -c)"; ok=0; }; \
	[ "$$(grep -oE 'sp_cold_path\(\); \{ sp_Shape \*_t[0-9]+ = \(sp_Shape \*\)\([^)]*\); sp_int _t[0-9]+ = sp_pd_[0-9a-f_]+\(' "$$tmp/tdc.c" | wc -l | tr -d ' ')" = 4 ] && \
	[ "$$(grep -oE 'sp_cold_path\(\); \{ sp_Shape \*_t[0-9]+ = \(sp_Shape \*\)\([^)]*\); sp_int _t[0-9]+ = sp_pd_[0-9a-f_]+\(' "$$tmp/tdc.c" | grep -oE 'sp_pd_[0-9a-f_]+' | sort -u | wc -l | tr -d ' ')" = 1 ] && \
	! grep -q 'sp_cold_path(); switch' "$$tmp/tdc.c" || { echo "infer-test: FAIL (each call on a base-held object wrote its own cold switch over the other classes below the base, where the sites share one, written once as a function)"; ok=0; }; \
	$(SPINEL) test/super_param_unrelated.rb -c --no-line-map -o "$$tmp/spu.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (super_param_unrelated: -c)"; ok=0; }; \
	for sig in 'sp_Bag_initialize(sp_Bag \*self, sp_PtrArray \* lv_xs)' 'sp_Other_via(sp_Other \*self, sp_PtrArray \* lv_xs)' 'sp_Calc_via(sp_Calc \*self, sp_PolyArray \* lv_xs)' 'sp_Keep_initialize(sp_Keep \*self, sp_PtrArray \* lv_xs)' 'sp_Root1_initialize(sp_Root1 \*self, sp_PtrArray \* lv_xs)' 'sp_Root3_initialize(sp_Root3 \*self, sp_PtrArray \* lv_xs)' 'sp_Root4_initialize(sp_Root4 \*self, sp_PtrArray \* lv_xs)' 'sp_Root5_initialize(sp_Root5 \*self, sp_PtrArray \* lv_xs)' 'sp_AlLeaf_initialize(sp_AlLeaf \*self, sp_PolyArray \* lv_xs)'; do \
	  grep -q "$$sig" "$$tmp/spu.c" || { echo "infer-test: FAIL (a super kept boxed a parameter it cannot reach, or left one it reaches narrowed: $$sig)"; ok=0; }; \
	done; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "infer-test: pass (1 of 3)"; else exit 1; fi
infer-test-2: $(SPINEL) $(SP_RT_LIB) $(if $(RBS_EXTRACT_TARGET),rbs-seed-extractor)
	@tmp=$$(mktemp -d /tmp/spinel-infer.XXXXXX); ok=1; \
	$(SPINEL) test/object_array_map_identity.rb -c --no-line-map -o "$$tmp/oai.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile object_array_map_identity)"; ok=0; }; \
	awk '/^struct sp_Store_s \{/,/^\}/' "$$tmp/oai.c" | grep -Fq 'sp_PtrArray * iv_items;' || { echo "infer-test: FAIL (a map answering its element kept an Array of one class boxed)"; ok=0; }; \
	$(SPINEL) test/allocate_own_def_keeps_ivar_types.rb -c --no-line-map -o "$$tmp/aod.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (allocate_own_def_keeps_ivar_types: -c)"; ok=0; }; \
	awk '/^struct sp_Pool_s \{/,/^\}/' "$$tmp/aod.c" | grep -Fq 'sp_bool iv_f;' || { echo "infer-test: FAIL (a program's own def allocate, called on an instance, boxed the ivars of its class as if Class#allocate left them unset)"; ok=0; }; \
	awk '/^struct sp_Slab_s \{/,/^\}/' "$$tmp/aod.c" | grep -Fq 'sp_int iv_size;' || { echo "infer-test: FAIL (a class's own allocate boxed its Integer ivar)"; ok=0; }; \
	$(SPINEL) test/allocate_send_setup_writes_first.rb -c --no-line-map -o "$$tmp/assw.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (allocate_send_setup_writes_first: -c)"; ok=0; }; \
	awk '/^struct sp_Sets_s \{/,/^\}/' "$$tmp/assw.c" | grep -Fq 'sp_bool iv_on;' || { echo "infer-test: FAIL (a __send__ of a method that writes the ivar first, after allocate, boxed the ivar as if it were left unset)"; ok=0; }; \
	$(SPINEL) test/allocate_ivar_set_run_unset_ivar.rb -c --no-line-map -o "$$tmp/aisr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (allocate_ivar_set_run_unset_ivar: -c)"; ok=0; }; \
	awk '/^struct sp_Flag_s \{/,/^\}/' "$$tmp/aisr.c" | grep -Fq 'sp_bool iv_on;' && awk '/^struct sp_Leaf_s \{/,/^\}/' "$$tmp/aisr.c" | grep -Fq 'sp_sym iv_tag_class;' || { echo "infer-test: FAIL (a run of instance_variable_set right after allocate, with Symbol names, boxed the ivars it sets as if they were left unset)"; ok=0; }; \
	$(SPINEL) packages/date/test/datetime_and_time.rb -c --no-line-map -o "$$tmp/dtt.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (datetime_and_time: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Date|DateTime)_s \{/ { c = 1 } c && /^\}/ { c = 0 } c && / iv_(jd|start|of|hour|min|sec);/ { print $$1 }' "$$tmp/dtt.c" | tr '\n' ' ')" = "sp_int sp_float sp_int sp_float sp_int sp_int sp_int sp_int " ] || { echo "infer-test: FAIL (Date's or DateTime's Integer and Float fields went boxed: a conversion bound back to its own parameter takes the parameter's kind)"; ok=0; }; \
	$(SPINEL) test/object_array_push_element_read.rb -c --no-line-map -o "$$tmp/oap.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (object_array_push_element_read: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Node|Ring|Bin)_s \{/ { c = $$2 } c && /iv_(links|members|items)/ { print c, $$1; c = "" }' "$$tmp/oap.c" | tr '\n' ' ')" = "sp_Node_s sp_PtrArray sp_Ring_s sp_PtrArray sp_Bin_s sp_PolyArray " ] || { echo "infer-test: FAIL (an element read of an Array of one class stored into another gave it no class, or one of a mixed Array narrowed it)"; ok=0; }; \
	$(SPINEL) test/ptr_array_push_poly_value.rb -c --no-line-map -o "$$tmp/pap.c" >/dev/null 2>&1 && $(SPINEL) test/ptr_array_push_poly_foreign_value.rb -c --no-line-map -o "$$tmp/paf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ptr_array_push_poly_value, ptr_array_push_poly_foreign_value: -c)"; ok=0; }; \
	[ "$$(grep -oE '^ +sp_[A-Za-z]+Array \* lv_(nodes|holes|a|b) = NULL;' "$$tmp/pap.c" | tr '\n' ' ' | tr -s ' ')" = " sp_PtrArray * lv_nodes = NULL; sp_PtrArray * lv_holes = NULL; sp_PtrArray * lv_a = NULL; sp_PtrArray * lv_b = NULL; " ] && [ "$$(grep -oE '^ +sp_[A-Za-z]+Array \* lv_(nodes|floats|later|stored) = NULL;' "$$tmp/paf.c" | tr '\n' ' ' | tr -s ' ')" = " sp_PolyArray * lv_nodes = NULL; sp_PolyArray * lv_floats = NULL; sp_PolyArray * lv_later = NULL; sp_PolyArray * lv_stored = NULL; " ] || { echo "infer-test: FAIL (a boxed value that may be the class kept an Array of one class boxed, or one that is no object of the program narrowed it)"; ok=0; }; \
	$(SPINEL) test/object_array_walk_ends_branch.rb -c --no-line-map -o "$$tmp/oaw.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (object_array_walk_ends_branch: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Bag|Box|Crate|Tray|Shelf)_s \{/ { c = $$2 } c && /iv_items/ { print c, $$1; c = "" }' "$$tmp/oaw.c" | tr '\n' ' ')" = "sp_Bag_s sp_PtrArray sp_Box_s sp_PtrArray sp_Crate_s sp_PtrArray sp_Tray_s sp_PtrArray sp_Shelf_s sp_PolyArray " ] || { echo "infer-test: FAIL (a walk ending a branch of an if, unless or case whose value is thrown away kept its Array boxed, or one whose value is read narrowed it)"; ok=0; }; \
	$(SPINEL) test/object_array_tail_walk_return.rb -c --no-line-map -o "$$tmp/oat.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (object_array_tail_walk_return: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Cell|Spot|Tile|Knot)_s \{/ { c = $$2 } c && /iv_links/ { print c, $$1; c = "" }' "$$tmp/oat.c" | tr '\n' ' ')" = "sp_Cell_s sp_PtrArray sp_Spot_s sp_PtrArray sp_Tile_s sp_PtrArray sp_Knot_s sp_PtrArray " ] || { echo "infer-test: FAIL (a method ending in a walk, after an early return, kept an Array of one class boxed)"; ok=0; }; \
	grep -qE '^static inline sp_PtrArray \* sp_Grid_open\(.*\);$$' "$$tmp/oat.c" && [ "$$(grep -cE '^static inline void sp_Grid_(visit|mark)\(.*\);$$' "$$tmp/oat.c")" = 2 ] && grep -q '^static inline void sp_Grid_first_far(' "$$tmp/oat.c" && grep -q '^static inline sp_RbVal sp_Grid_first_peg(' "$$tmp/oat.c" && grep -qE 'sp_PtrArray \* sp_pick\(sp_PtrArray \* lv_xs' "$$tmp/oat.c" || { echo "infer-test: FAIL (a method ending in a walk, or with a bare return, answered its Array boxed, or a walk that breaks answered it narrowed)"; ok=0; }; \
	$(SPINEL) test/narrow_walk_value_in_tail_branch.rb -c --no-line-map -o "$$tmp/nwv.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (narrow_walk_value_in_tail_branch: -c)"; ok=0; }; \
	grep -qE '^  sp_PtrArray \* iv_roots;$$' "$$tmp/nwv.c" || { echo "infer-test: FAIL (narrow_walk_value_in_tail_branch: a call in a branch at a method's end counted as read though its method is not, and an object array its walk hands on stayed boxed)"; ok=0; }; \
	$(SPINEL) test/int_table_own_row_moves.rb -c --no-line-map -o "$$tmp/itm.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (int_table_own_row_moves: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Heap|Plain)_s \{/ { c = $$2 } c && /iv_heap/ { print c, $$1; c = "" }' "$$tmp/itm.c" | tr '\n' ' ')" = "sp_Heap_s sp_PtrArray sp_Plain_s sp_PtrArray " ] || { echo "infer-test: FAIL (a table of Integer rows that moves its own rows stayed boxed under a signature)"; ok=0; }; \
	$(SPINEL) test/int_table_row_through_second_table.rb -c --no-line-map -o "$$tmp/irt.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (int_table_row_through_second_table: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Through|AllRows)_s \{/ { c = $$2 } c && /iv_rows/ { print c, $$1; c = "" }' "$$tmp/irt.c" | tr '\n' ' ')" = "sp_Through_s sp_PolyArray sp_AllRows_s sp_PtrArray " ] || { echo "infer-test: FAIL (a table filled from a boxed Array's element through a second table narrowed, or one whose every row is an Integer Array stayed boxed)"; ok=0; }; \
	$(SPINEL) test/param_int_table_literal.rb -c --no-line-map -o "$$tmp/pitl.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (param_int_table_literal: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Grid|Holder)_s \{/ { c = $$2 } c && /iv_rows/ { print c, $$1; c = "" }' "$$tmp/pitl.c" | tr '\n' ' ')" = "sp_Grid_s sp_PtrArray sp_Holder_s sp_PtrArray " ] && grep -qE '^static inline .*sp_int sp_row_sum\(sp_PtrArray \* lv_src\);$$' "$$tmp/pitl.c" && grep -qE '^static inline .*sp_int sp_corner\(sp_PtrArray \* lv_t\);$$' "$$tmp/pitl.c" && grep -qE '^static inline .*sp_describe\(sp_PolyArray \* lv_t\);$$' "$$tmp/pitl.c" && grep -qE '^static inline .*sp_push_odd\(sp_PolyArray \* lv_t\);$$' "$$tmp/pitl.c" && grep -qE '^static inline .*sp_rb_float_sum\(sp_PtrArray \* lv_rows\);$$' "$$tmp/pitl.c" || { echo "infer-test: FAIL (a literal of Integer or Float rows passed to a method kept its parameter boxed, or one with a String row or a String pushed narrowed it)"; ok=0; }; \
	$(SPINEL) test/nested_table_clear_stays_typed.rb -c --no-line-map -o "$$tmp/ntc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (nested_table_clear_stays_typed: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_[A-Za-z]+_s \{/ { c = $$2 } /^\}/ { c = "" } c && /iv_(columns|rows);/ { print c, $$1, $$NF }' "$$tmp/ntc.c" | tr '\n' ' ')" = "sp_Columns_s sp_PtrArray iv_columns; sp_Bins_s sp_PtrArray iv_rows; " ] && grep -qE '^static inline sp_float sp_local_clear\(sp_int lv_n\)' "$$tmp/ntc.c" || { echo "infer-test: FAIL (clear on a table of Float or Integer rows made it a general Array)"; ok=0; }; \
	$(SPINEL) test/table_empty_row_literal.rb -c --no-line-map -o "$$tmp/terl.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (table_empty_row_literal: -c)"; ok=0; }; \
	[ "$$(grep -oE '^ +sp_[A-Za-z]+Array \* lv_[xyfwzt] = NULL;' "$$tmp/terl.c" | tr '\n' ' ' | tr -s ' ')" = " sp_PolyArray * lv_x = NULL; sp_PolyArray * lv_y = NULL; sp_PolyArray * lv_f = NULL; sp_PtrArray * lv_w = NULL; sp_PtrArray * lv_z = NULL; sp_PtrArray * lv_t = NULL; " ] && awk '/^struct sp_Grid_s \{/,/^\}/' "$$tmp/terl.c" | grep -q 'sp_PolyArray \* iv_rows;' || { echo "infer-test: FAIL (a table whose empty row was built as a general Array narrowed, or one whose empty rows are built as rows stayed boxed)"; ok=0; }; \
	if [ -f "$(RBS_INC)/rbs/parser.h" ]; then \
	$(SPINEL) test/rbs-seed/nested_array_literal_rows.rb --rbs test/rbs-seed/sig -c --no-line-map -o "$$tmp/nalr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (nested_array_literal_rows: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_Table_s \{/,/^\}/' "$$tmp/nalr.c" | grep -cE 'sp_PtrArray \* iv_(ints|floats);')" = 2 ] || { echo "infer-test: FAIL (a seeded table whose empty rows are pushed into stayed boxed)"; ok=0; }; \
	else echo "infer-test: nested_array_literal_rows skipped (no rbs parser)"; fi; \
	if [ -f "$(RBS_INC)/rbs/parser.h" ]; then \
	$(SPINEL) test/renarrow_param_fed_return.rb --strict-rbs -c --no-line-map -o "$$tmp/rpf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (renarrow_param_fed_return: refused under --strict-rbs)"; ok=0; }; \
	awk '/^struct sp_Node_s \{/,/^\}/' "$$tmp/rpf.c" | grep -q 'sp_float iv_value;' && grep -qE '^static inline .*sp_float sp_Rng_draw\(sp_Rng \*self, sp_float lv_mean, sp_float lv_sd\);$$' "$$tmp/rpf.c" || { echo "infer-test: FAIL (a return boxed through a parameter the re-narrow re-binds stayed boxed)"; ok=0; }; \
	$(SPINEL) test/renarrow_store_fed_site_floor.rb --strict-rbs -c --no-line-map -o "$$tmp/rsf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (renarrow_store_fed_site_floor: refused under --strict-rbs)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Ctx|Forest)_s \{/ { c = $$2 } c && /iv_(resid|pr_buf)/ { print c, $$1; c = "" }' "$$tmp/rsf.c" | tr '\n' ' ')" = "sp_Ctx_s sp_FloatArray sp_Forest_s sp_FloatArray " ] || { echo "infer-test: FAIL (an alias group's site floor set through a store of a value the re-narrow resets stayed general)"; ok=0; }; \
	$(SPINEL) test/array_index_answer_never_nil_bit_recv.rb --strict-rbs -c --no-line-map -o "$$tmp/ainn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_index_answer_never_nil_bit_recv: a bit operation on a receiver never nil boxed the index answers, refused under --strict-rbs)"; ok=0; }; \
	$(SPINEL) test/array_index_answer_never_nil_builtin_recv.rb --strict-rbs -c --no-line-map -o "$$tmp/ainb.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_index_answer_never_nil_builtin_recv: a bit operation on a builtin's never-nil Integer answer boxed the index answers, refused under --strict-rbs)"; ok=0; }; \
	$(SPINEL) test/array_index_answer_never_nil_method_recv.rb --strict-rbs -c --no-line-map -o "$$tmp/ainm.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_index_answer_never_nil_method_recv: a bit operation on a method's never-nil answer boxed the index answers, refused under --strict-rbs)"; ok=0; }; \
	$(SPINEL) test/array_index_answer_never_nil_method_tail_return.rb --strict-rbs -c --no-line-map -o "$$tmp/aint.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_index_answer_never_nil_method_tail_return: a bit operation on a method's never-nil tail return boxed the index answers, refused under --strict-rbs)"; ok=0; }; \
	{ $(SPINEL) test/array_index_answer_or_default.rb --strict-rbs -c --no-line-map -o "$$tmp/aino.c" >/dev/null 2>&1 && ! grep -q 'sp_poly_truthy(_t' "$$tmp/aino.c"; } || { echo "infer-test: FAIL (array_index_answer_or_default: an index answer whose nil an || replaces was boxed for a bit operation elsewhere)"; ok=0; }; \
	{ $(SPINEL) test/array_index_answer_bitwise_or_nil.rb --strict-rbs -o "$$tmp/aion" >/dev/null 2>&1 && "$$tmp/aion" 2>/dev/null | cmp -s - test/array_index_answer_bitwise_or_nil.rb.expected; } || { echo "infer-test: FAIL (array_index_answer_bitwise_or_nil: under --strict-rbs, a nil beside an index answer's || default was not dispatched as nil by a bit operation)"; ok=0; }; \
	{ $(SPINEL) test/param_default_rbs_pinned.rb --strict-rbs -o "$$tmp/pdrp" >/dev/null 2>&1 && "$$tmp/pdrp" >"$$tmp/pdrp.out" 2>/dev/null && cmp -s "$$tmp/pdrp.out" test/param_default_rbs_pinned.rb.expected; } || { echo "infer-test: FAIL (param_default_rbs_pinned: under --strict-rbs, a default of a method with an RBS signature was moved into its body and refused)"; ok=0; }; \
	if $(SPINEL) test/array_index_answer_or_default_nilable.rb --strict-rbs -o "$$tmp/aionn" >/dev/null 2>"$$tmp/aionn.err"; then "$$tmp/aionn" 2>/dev/null | cmp -s - test/array_index_answer_or_default_nilable.rb.expected; else grep -q 'strict-rbs: inline RBS annotation contradicted: pick is declared' "$$tmp/aionn.err"; fi || { echo "infer-test: FAIL (array_index_answer_or_default_nilable: under --strict-rbs, a method declared Integer? was neither refused for its boxed answer nor was its nil dispatched as nil by a bit operation)"; ok=0; }; \
	else echo "infer-test: renarrow_param_fed_return, renarrow_store_fed_site_floor skipped (no rbs parser)"; fi; \
	for t in rbs_seed_param_shares_caller_array; do \
	  rm -rf "$$tmp/rtsig" && mkdir -p "$$tmp/rtsig" && $(SPINEL) test/infer/$$t.rb --emit-rbs -o "$$tmp/rtsig/$$t.rbs" >/dev/null 2>&1 && \
	  $(SPINEL) test/infer/$$t.rb --rbs "$$tmp/rtsig" -o "$$tmp/rt" >/dev/null 2>&1 && "$$tmp/rt" > "$$tmp/rt.out" 2>&1 && cmp -s "$$tmp/rt.out" test/infer/$$t.rb.expected || { echo "infer-test: FAIL (--rbs with $$t's own --emit-rbs did not run as the program: a seeded parameter copied the caller's Array)"; ok=0; }; \
	done; \
	$(SPINEL) test/while_tail_answers_nil.rb -c --no-line-map -o "$$tmp/wtn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (while_tail_answers_nil: -c)"; ok=0; }; \
	for m in load_row scale drain pad; do \
	grep -qE "^static inline void sp_Loader_s_$$m\(" "$$tmp/wtn.c" || { echo "infer-test: FAIL (while_tail_answers_nil: Loader.$$m, ending in a loop no caller reads, returns a boxed value rather than nothing)"; ok=0; }; \
	done; \
	$(SPINEL) test/while_tail_nil_values.rb -c --no-line-map -o "$$tmp/wtv.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (while_tail_nil_values: -c)"; ok=0; }; \
	grep -qE '^static inline sp_oint sp_ret_or_while\(sp_int lv_n\);$$' "$$tmp/wtv.c" && grep -qE '^static inline sp_ofloat sp_ret_or_until_f\(sp_int lv_n\);$$' "$$tmp/wtv.c" && \
	grep -qE '^static inline sp_Pt \* sp_rb_obj_or_while\(sp_int lv_n\);$$' "$$tmp/wtv.c" || { echo "infer-test: FAIL (while_tail_nil_values: a method that returns a number or an object early and ends in a loop boxed its value or lost the nil)"; ok=0; }; \
	$(SPINEL) test/while_tail_nil_object.rb -c --no-line-map -o "$$tmp/wto.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (while_tail_nil_object: -c)"; ok=0; }; \
	grep -qE '^static inline sp_Hit \* sp_rb_scan\(sp_String \* lv_s, sp_String \* lv_ch\);$$' "$$tmp/wto.c" && grep -qE '^static inline sp_Mark \* sp_rb_mark\(sp_int lv_n\);$$' "$$tmp/wto.c" && \
	grep -qE '^static inline sp_Cell \* sp_rb_cell\(sp_int lv_n\);$$' "$$tmp/wto.c" || { echo "infer-test: FAIL (while_tail_nil_object: a method that returns an object early and ends in a loop boxed its value or took it by value, losing the nil)"; ok=0; }; \
	for t in cmethod_copy_folded_override_arms cmethod_copy_folded_tail_new cmethod_copy_fold_receiver_classes cmethod_copy_folded_ctor_types cmethod_copy_folded_local_new cmethod_copy_folded_self_value; do \
	SPINEL_CM_FOLD=1 $(SPINEL) test/$$t.rb -o "$$tmp/cmf" >/dev/null 2>&1 && "$$tmp/cmf" 2>/dev/null | cmp -s - test/$$t.rb.expected || { echo "infer-test: FAIL ($$t: with every class-method copy that can fold folded, it answered another value)"; ok=0; }; \
	done; \
	$(SPINEL) test/file_open_block_value.rb -c --no-line-map -o "$$tmp/fob.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (file_open_block_value: -c)"; ok=0; }; \
	grep -qE '^static (inline |[A-Z_]+ )*void sp_PredWriter_s_write_scalar\(.*\);$$' "$$tmp/fob.c" && grep -qE '^static (inline |[A-Z_]+ )*sp_int sp_line_count\(.*\);$$' "$$tmp/fob.c" && grep -qE '^static (inline |[A-Z_]+ )*sp_oint sp_maybe\(.*\);$$' "$$tmp/fob.c" || { echo "infer-test: FAIL (file_open_block_value: File.open with a block boxed its block's value)"; ok=0; }; \
	rm -rf "$$tmp/rfsig" && mkdir -p "$$tmp/rfsig" && $(SPINEL) test/infer/rbs_seed_ivar_fresh_array.rb --emit-rbs -o "$$tmp/rfsig/rf.rbs" >/dev/null 2>&1 && \
	  $(SPINEL) test/infer/rbs_seed_ivar_fresh_array.rb --rbs "$$tmp/rfsig" -o "$$tmp/rf" >/dev/null 2>&1 && "$$tmp/rf" > "$$tmp/rf.out" 2>&1 && cmp -s "$$tmp/rf.out" test/infer/rbs_seed_ivar_fresh_array.rb.expected || { echo "infer-test: FAIL (--rbs with rbs_seed_ivar_fresh_array's own --emit-rbs refused a new typed Array stored into an Array[untyped] ivar)"; ok=0; }; \
	$(SPINEL) test/abstract_raise_by_value.rb -c --no-line-map -o "$$tmp/arv.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (abstract_raise_by_value: -c)"; ok=0; }; \
	grep -qE '^static inline .*sp_Dflt  sp_One_defaults\(sp_One \*self\);$$' "$$tmp/arv.c" || { echo "infer-test: FAIL (abstract_raise_by_value: an abstract method that only raises counted as answering nil, so its subclasses' object lost its by-value struct)"; ok=0; }; \
	$(SPINEL) test/unread_return_void.rb -c --no-line-map -o "$$tmp/urv.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (unread_return_void: -c)"; ok=0; }; \
	[ "$$(grep -cE '^static (inline )?(SP_ALWAYS_INLINE )?void sp_(Md_put_pair|Rows_fill_rows|Meta_s_(modif|unless_end|if_end|by_kind|by_pattern|early|early_value|pair_out|pair_guarded|relay|save_rows))\(.*\);$$' "$$tmp/urv.c")" = 13 ] || { echo "infer-test: FAIL (unread_return_void: a method whose value nothing reads, ending in a conditional, a case, an early return or a block call, kept a C result)"; ok=0; }; \
	$(SPINEL) test/unread_return_read.rb -c --no-line-map -o "$$tmp/urr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (unread_return_read: -c)"; ok=0; }; \
	urr='sp_(Exp_s_(meta|wrap|ret|sent|made)|Md_add|Kid_go|Oops_message|Log_(write|cur|first_big)|Counter_bump)\(.*\);$$'; \
	[ "$$(grep -cE "^static .* $$urr" "$$tmp/urr.c")" = 12 ] && ! grep -qE "^static .*void $$urr" "$$tmp/urr.c" || { echo "infer-test: FAIL (unread_return_read: a method whose value a call, a return, a block, a super, a send, a Method or the runtime reads, or that the runtime may call, lost its C result)"; ok=0; }; \
	$(SPINEL) test/unread_return_receiver.rb -c --no-line-map -o "$$tmp/urx.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (unread_return_receiver: -c)"; ok=0; }; \
	[ "$$(grep -cE '^static (inline |[A-Z_]+ )*void sp_(Columns_emit|Lookups_emit|Tag_mark|Layer_lay)\(.*\);$$' "$$tmp/urx.c")" = 4 ] && [ "$$(grep -cE '^static .* sp_(Decision_s_emit|Pen_mark|Ink_mark|Plan_s_lay)\(.*\);$$' "$$tmp/urx.c")" = 4 ] && ! grep -qE '^static .*void sp_(Decision_s_emit|Pen_mark|Ink_mark|Plan_s_lay)\(' "$$tmp/urx.c" || { echo "infer-test: FAIL (unread_return_receiver: a method a kept call's receiver cannot reach stayed read by its name, or one it may reach lost its C result)"; ok=0; }; \
	$(SPINEL) test/unread_return_core_named.rb -c --no-line-map -o "$$tmp/urn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (unread_return_core_named: -c)"; ok=0; }; \
	[ "$$(grep -cE '^static (inline |[A-Z_]+ )*void sp_(Job_s_run|Job_s_exec|Batch_s_push|Batch_s_append)\(.*\);$$' "$$tmp/urn.c")" = 4 ] && [ "$$(grep -E '^static .* \*?sp_(Kept_s_store|Held_s_update|Captured_s_fill|Listed_s_insert|Shown_s_write)\(.*\);$$' "$$tmp/urn.c" | grep -cvE '^static .*void sp_')" = 5 ] || { echo "infer-test: FAIL (unread_return_core_named: a class method named as a core method, of a class no code holds as a value, kept a value nothing reads, or one that is read, called back or whose module is a value lost it)"; ok=0; }; \
	$(SPINEL) test/unread_return_block_tail.rb -c --no-line-map -o "$$tmp/ubt.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (unread_return_block_tail: -c)"; ok=0; }; \
	[ "$$(grep -cE '^static (inline |[A-Z_]+ )*void sp_Fit_(record_draw|note_row)\(.*\);$$' "$$tmp/ubt.c")" = 2 ] && [ "$$(grep -cE '^static .* sp_Fit_(fed|gen_fed|mapped)\(.*\);$$' "$$tmp/ubt.c")" = 3 ] && ! grep -qE '^static .*void sp_Fit_(fed|gen_fed|mapped)\(' "$$tmp/ubt.c" || { echo "infer-test: FAIL (unread_return_block_tail: a block's last call whose answer the C drops kept its value, or one whose answer the C holds lost it)"; ok=0; }; \
	$(SPINEL) test/unread_return_block_proc.rb -c --no-line-map -o "$$tmp/ubp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (unread_return_block_proc: -c)"; ok=0; }; \
	grep -qE '^static (inline |[A-Z_]+ )*void sp_Fit_tallied\(.*\);$$' "$$tmp/ubp.c" || { echo "infer-test: FAIL (unread_return_block_proc: a block's last call kept its value where the block runs as a proc whose answers Ruby throws away)"; ok=0; }; \
	$(SPINEL) test/unread_return_super_in_copy.rb -c --no-line-map -o "$$tmp/usc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (unread_return_super_in_copy: -c)"; ok=0; }; \
	grep -qE '^static (inline |[A-Z_]+ )*void sp_Acc_note_it\(.*\);$$' "$$tmp/usc.c" || { echo "infer-test: FAIL (unread_return_super_in_copy: a super in a proc form's copy of a body, which hangs from no def, read every method of the program)"; ok=0; }; \
	if [ -f "$(RBS_INC)/rbs/parser.h" ]; then \
	grep -qE '^static .* sp_Exp_s_seeded\(.*\);$$' "$$tmp/urr.c" && ! grep -qE '^static .*void sp_Exp_s_seeded\(' "$$tmp/urr.c" || { echo "infer-test: FAIL (unread_return_read: a declared container return the run time checks lost its C result)"; ok=0; }; \
	$(SPINEL) test/symbol_data_return_narrow.rb -c --no-line-map -o "$$tmp/sdr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (symbol_data_return_narrow: -c)"; ok=0; }; \
	awk '/^struct sp_Graph_s \{/,/^\}/' "$$tmp/sdr.c" | grep -Fq 'sp_PtrArray * iv_inits;' && grep -qE '^static inline SP_ALWAYS_INLINE sp_PtrArray \* sp_Graph_int64\(' "$$tmp/sdr.c" || { echo "infer-test: FAIL (symbol_data_return_narrow: a Symbol held as data kept boxed the declared Array a method of its name pushes to)"; ok=0; }; \
	else echo "infer-test: unread_return_read seeded and symbol_data_return_narrow skipped (no rbs parser)"; fi; \
	$(SPINEL) test/dropped_nil_value_by_value.rb -c --no-line-map -o "$$tmp/dnv.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (dropped_nil_value_by_value: -c)"; ok=0; }; \
	grep -qE '^static inline .*sp_D  sp_mk\(sp_int lv_n\);$$' "$$tmp/dnv.c" && grep -qE '^static inline .*sp_E \* sp_mke\(sp_int lv_n\);$$' "$$tmp/dnv.c" && \
	grep -qE '^static inline .*sp_F \* sp_mkf\(sp_int lv_n\);$$' "$$tmp/dnv.c" || { echo "infer-test: FAIL (dropped_nil_value_by_value: a statement's thrown-away nil took a class off its by-value struct, or a used or parenthesized one did not)"; ok=0; }; \
	for t in renarrow_site_floor_alias_holds renarrow_site_floor_store_holds renarrow_site_floor_poly_recv_holds renarrow_site_floor_getter_poly_recv_holds renarrow_site_floor_reader_combination_holds renarrow_site_floor_reader_permutation_holds renarrow_site_floor_reader_permutation_all_holds renarrow_site_floor_reader_repeated_combination_holds renarrow_site_floor_reader_repeated_permutation_holds; do \
	$(SPINEL) test/$$t.rb -c --no-line-map -o "$$tmp/$$t.c" >/dev/null 2>&1 || { echo "infer-test: FAIL ($$t: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Ctx|Forest)_s \{/ { c = $$2 } c && /iv_(resid|buf);/ { print c, $$1; c = "" }' "$$tmp/$$t.c" | tr '\n' ' ')" = "sp_Ctx_s sp_PolyArray sp_Forest_s sp_PolyArray " ] || { echo "infer-test: FAIL ($$t: a site floor that holds for a reason of its own was reset, or what took the site's Array lost its kind)"; ok=0; }; \
	done; \
	for t in renarrow_site_floor_reader_local renarrow_site_floor_reader_local_iter renarrow_site_floor_getter_local renarrow_site_floor_reader_elems renarrow_site_floor_reader_blocks renarrow_site_floor_reader_enum renarrow_site_floor_reader_args; do \
	$(SPINEL) test/$$t.rb -c --no-line-map -o "$$tmp/$$t.c" >/dev/null 2>&1 || { echo "infer-test: FAIL ($$t: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Ctx|Forest)_s \{/ { c = $$2 } c && /iv_(resid|buf);/ { print c, $$1; c = "" }' "$$tmp/$$t.c" | tr '\n' ' ')" = "sp_Ctx_s sp_FloatArray sp_Forest_s sp_FloatArray " ] || { echo "infer-test: FAIL ($$t: a site floor whose Array a reader hands to a local kept the general Array)"; ok=0; }; \
	done; \
	$(SPINEL) test/renarrow_site_floor_empty_literal_writer.rb -c --no-line-map -o "$$tmp/rsfe.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (renarrow_site_floor_empty_literal_writer: -c)"; ok=0; }; \
	[ "$$(awk '/^struct sp_(Ctx|Forest)_s \{/ { c = $$2 } /^\}/ { c = "" } c && /iv_(fit_r|resid|pr_buf);/ { print c, $$1 }' "$$tmp/rsfe.c" | tr '\n' ' ')" = "sp_Ctx_s sp_FloatArray sp_Ctx_s sp_FloatArray sp_Forest_s sp_FloatArray " ] || { echo "infer-test: FAIL (renarrow_site_floor_empty_literal_writer: an empty [] another writer stores into a slot the site's Array goes into kept the site floor general)"; ok=0; }; \
	for t in renarrow_site_floor_getter_self renarrow_site_floor_getter_stmts renarrow_site_floor_getter_enum; do \
	$(SPINEL) test/$$t.rb -c --no-line-map -o "$$tmp/$$t.c" >/dev/null 2>&1 || { echo "infer-test: FAIL ($$t: -c)"; ok=0; }; \
	awk '/^struct sp_Forest_s \{/,/^\}/' "$$tmp/$$t.c" | grep -q 'sp_FloatArray \* iv_buf;' || { echo "infer-test: FAIL ($$t: a site floor whose Array a getter of the object's own hands to a local kept the general Array)"; ok=0; }; \
	done; \
	for t in renarrow_site_floor_reader_enum_holds renarrow_site_floor_getter_enum_holds renarrow_site_floor_reader_args_holds; do \
	$(SPINEL) test/$$t.rb -c --no-line-map -o "$$tmp/$$t.c" >/dev/null 2>&1 || { echo "infer-test: FAIL ($$t: -c)"; ok=0; }; \
	awk '/^struct sp_Forest_s \{/,/^\}/' "$$tmp/$$t.c" | grep -q 'sp_PolyArray \* iv_buf;' || { echo "infer-test: FAIL ($$t: a site floor that a builtin's answer, a container or an element's == keeps the Array of was reset)"; ok=0; }; \
	done; \
	for t in renarrow_param_elem_write renarrow_param_elem_write_ivar; do \
	$(SPINEL) test/$$t.rb -c --no-line-map -o "$$tmp/$$t.c" >/dev/null 2>&1 || { echo "infer-test: FAIL ($$t: refused, an Array parameter a value boxed until the fixpoint settled made general)"; ok=0; }; \
	grep -qE '^static inline (sp_int|void) sp_Tree_s_fill\(sp_Ctx \* lv_ctx, sp_FloatArray \* lv_hz, sp_int lv_n\);$$' "$$tmp/$$t.c" && \
	awk '/^struct sp_Forest_s \{/,/^\}/' "$$tmp/$$t.c" | grep -q 'sp_FloatArray \* iv_hr;' || { echo "infer-test: FAIL ($$t: an element write of a value boxed until the fixpoint settled made the parameter or the caller's Array general)"; ok=0; }; \
	done; \
	$(SPINEL) test/renarrow_param_elem_write_boxed.rb -c --no-line-map -o "$$tmp/rpeb.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (renarrow_param_elem_write_boxed: -c)"; ok=0; }; \
	awk '/^struct sp_Holder_s \{/,/^\}/' "$$tmp/rpeb.c" | grep -q 'sp_PolyArray \* iv_a;' && grep -qE '^static inline SP_ALWAYS_INLINE sp_int sp_Tool_s_put\(sp_PolyArray \* lv_a, sp_RbVal lv_v\);$$' "$$tmp/rpeb.c" && \
	grep -qE '^ +sp_PolyArray \* lv_buf = NULL;$$' "$$tmp/rpeb.c" || { echo "infer-test: FAIL (an element write of a value that stays boxed, held until the re-narrow, left the parameter or the caller's Array typed)"; ok=0; }; \
	for t in renarrow_param_elem_write_builtin renarrow_param_elem_write_chain; do \
	$(SPINEL) --int-overflow=promote test/$$t.rb -o "$$tmp/$$t.pr" >/dev/null 2>&1 && "$$tmp/$$t.pr" 2>&1 | cmp -s - test/$$t.rb.expected || { echo "infer-test: FAIL ($$t: under --int-overflow=promote a builtin call rewritten while a held store kept its receiver typed stayed on the Integer copy)"; ok=0; }; \
	done; \
	$(SPINEL) test/renarrow_param_elem_write_chain.rb -c --no-line-map -o "$$tmp/rpec.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (renarrow_param_elem_write_chain: -c)"; ok=0; }; \
	! grep -q 'sp_sum_step' "$$tmp/rpec.c" || { echo "infer-test: FAIL (renarrow_param_elem_write_chain: a store held until the re-narrow decided after it, and the guard in the sum block no longer narrowed)"; ok=0; }; \
	$(SPINEL) test/table_row_to_mutating_param.rb -c --no-line-map -o "$$tmp/trm.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (table_row_to_mutating_param: -c, a walked row handed to a method storing another kind was refused)"; ok=0; }; \
	grep -qE '^ +sp_PolyArray \* lv_t1 = NULL;$$' "$$tmp/trm.c" && grep -qE '^ +sp_PtrArray \* lv_t10 = NULL;$$' "$$tmp/trm.c" || { echo "infer-test: FAIL (a table whose walked row a method stores another kind into narrowed, or one whose rows go to no such method stayed boxed)"; ok=0; }; \
	$(SPINEL) test/table_printed_narrows.rb -c --no-line-map -o "$$tmp/tpn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (table_printed_narrows: -c)"; ok=0; }; \
	[ "$$(grep -oE '^ +sp_[A-Za-z]+Array \* lv_([xyfbezw]|errs|pts) = NULL;' "$$tmp/tpn.c" | tr '\n' ' ' | tr -s ' ')" = " sp_PtrArray * lv_x = NULL; sp_PtrArray * lv_y = NULL; sp_PtrArray * lv_f = NULL; sp_PtrArray * lv_b = NULL; sp_PtrArray * lv_e = NULL; sp_PolyArray * lv_z = NULL; sp_PolyArray * lv_w = NULL; sp_PolyArray * lv_errs = NULL; sp_PolyArray * lv_pts = NULL; " ] && grep -qE '^static inline sp_PtrArray \* sp_bump\(sp_PtrArray \* lv_t\);$$' "$$tmp/tpn.c" && awk '/^struct sp_Grid_s \{/,/^\}/' "$$tmp/tpn.c" | grep -q 'sp_PtrArray \* iv_rows;' || { echo "infer-test: FAIL (a table handed to a printer stayed boxed, or one whose p value is used or an Array of objects narrowed)"; ok=0; }; \
	$(SPINEL) test/flat_map_concat_int_rows_narrow.rb -c --no-line-map -o "$$tmp/fmc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (flat_map_concat_int_rows_narrow: -c)"; ok=0; }; \
	[ "$$(grep -oE '^ +sp_[A-Za-z]+Array \* lv_(pal|rng|np|cat|cat2|self_cat|mixed|strs) = NULL;' "$$tmp/fmc.c" | tr '\n' ' ' | tr -s ' ')" = " sp_PtrArray * lv_pal = NULL; sp_PtrArray * lv_rng = NULL; sp_PtrArray * lv_np = NULL; sp_PtrArray * lv_cat = NULL; sp_PtrArray * lv_cat2 = NULL; sp_PtrArray * lv_self_cat = NULL; sp_PolyArray * lv_mixed = NULL; sp_PolyArray * lv_strs = NULL; " ] || { echo "infer-test: FAIL (a table of Integer rows built by flat_map or concat stayed boxed, or one with other rows narrowed)"; ok=0; }; \
	$(SPINEL) test/late_ivar_widen_keeps_shared_param.rb -c --no-line-map -o "$$tmp/lrp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (late_ivar_widen_keeps_shared_param: -c)"; ok=0; }; \
	grep -qE '^ +sp_FloatArray \* lv_x = NULL;$$' "$$tmp/lrp.c" && grep -qE 'sp_F_total\(sp_F \*self, sp_FloatArray \* lv_a\);$$' "$$tmp/lrp.c" || { echo "infer-test: FAIL (a parameter an ivar widened after the fixpoint and a caller's typed local are both bound into, or that local, was made the general Array or boxed)"; ok=0; }; \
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
	  grep -q -w "sp_PtrArray \\* $$v" "$$tmp/oaf.c" || { echo "infer-test: FAIL (obj_array_filters: a filter left $$v boxed)"; ok=0; }; \
	done; \
	$(SPINEL) test/obj_array_self_answering_filters.rb -c --no-line-map -o "$$tmp/osa.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (obj_array_self_answering_filters: -c)"; ok=0; }; \
	for cls in Shelf Bin Queue2; do \
	  awk "/^struct sp_$${cls}_s \\{/,/^\\}/" "$$tmp/osa.c" | grep -Fq 'sp_PtrArray * iv_items;' || { echo "infer-test: FAIL (a read of delete_if, keep_if, sort! or sort_by!'s value left $$cls's @items boxed)"; ok=0; }; \
	done; \
	$(SPINEL) test/obj_array_pick_narrowed.rb -c --no-line-map -o "$$tmp/opn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (obj_array_pick_narrowed: -c)"; ok=0; }; \
	for v in by_max by_min cmp_max cmp_min pool empty one bad shrink grow; do \
	  grep -q -w "sp_PtrArray \\* lv_$$v" "$$tmp/opn.c" || { echo "infer-test: FAIL (obj_array_pick_narrowed: max_by, min_by, a comparator's max or min, or sample left $$v boxed)"; ok=0; }; \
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
	  ! echo "$$body" | grep -v 'sp_gc_frame_hdr' | sed 's/sp_nil_recv_raise_args([^;]*;//g' | grep -q -e 'sp_RbVal' -e 'sp_box' || { echo "infer-test: FAIL (array_tuple_destructure: $$f boxes an element of a pair)"; ok=0; }; \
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
	$(SPINEL) test/infer/emit_types_owner.rb --emit-types -o "$$tmp/eto.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on emit_types_owner)"; exit 1; }; \
	grep -q '"line":8,"col":14,.*"name":"by","type":"int",.*"owner":"Ticks"}' "$$tmp/eto.json" || { echo "infer-test: FAIL (--emit-types: an includer's analysis of a module method names its owner)"; ok=0; }; \
	grep -q '"line":8,"col":14,.*"name":"by","type":"float",.*"owner":"Meter"}' "$$tmp/eto.json" || { echo "infer-test: FAIL (--emit-types: each includer's analysis has its own record)"; ok=0; }; \
	grep -q '"line":24,"col":8,.*"name":"x","type":"string",.*"owner":"B","singleton":true}' "$$tmp/eto.json" || { echo "infer-test: FAIL (--emit-types: a subclass's analysis of a class method names its owner)"; ok=0; }; \
	grep -q '"line":7,"col":11,.*"name":"by","type":"int","rbs":"Integer","nullable":false}' "$$tmp/eto.json" || { echo "infer-test: FAIL (--emit-types: a record alone at its place has no owner)"; ok=0; }; \
	$(SPINEL) test/infer/emit_types_owner_path.rb --emit-types -o "$$tmp/etp.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on emit_types_owner_path)"; exit 1; }; \
	grep -q '"line":7,.*"kind":"DefNode","name":"v",.*"owner":"A::Item"' "$$tmp/etp.json" && grep -q '"line":15,.*"kind":"DefNode","name":"v",.*"owner":"B::Item"' "$$tmp/etp.json" && grep -q '"line":10,.*"kind":"DefNode","name":"n",.*"owner":"A::Box"' "$$tmp/etp.json" || { echo "infer-test: FAIL (--emit-types: a def's owner is its class's Ruby path)"; ok=0; }; \
	grep -q '"line":18,.*"kind":"CallNode","name":"v",.*"callee":"A::Item#v"' "$$tmp/etp.json" && grep -q '"line":19,.*"kind":"CallNode","name":"v",.*"callee":"B::Item#v"' "$$tmp/etp.json" && grep -q '"line":20,.*"kind":"CallNode","name":"n",.*"callee":"A::Box#n"' "$$tmp/etp.json" || { echo "infer-test: FAIL (--emit-types: a call's callee is its class's Ruby path)"; ok=0; }; \
	$(SPINEL) test/infer/emit_types_rbs_version_entry.rb --emit-types -o "$$tmp/eve.json" >/dev/null 2>&1 && $(SPINEL) test/infer/emit_types_rbs_version_entry.rb --emit-rbs -o "$$tmp/eve.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types or --emit-rbs on emit_types_rbs_version_entry)"; exit 1; }; \
	grep -qx '  def self.s_on: () -> Integer' "$$tmp/eve.rbs" && grep -qx '  def rest: (untyped, \*untyped) -> Array\[untyped\] # spinel: widened to untyped (slow path)' "$$tmp/eve.rbs" && [ "$$(grep -cx '  def q: () -> Symbol' "$$tmp/eve.rbs")" = 2 ] || { echo "infer-test: FAIL (--emit-rbs wrote the entry over a method's versions as one of them)"; cat "$$tmp/eve.rbs"; ok=0; }; \
	for m in C:9:self.s_on C:10:rest K:15:q L:32:a; do \
	  o=$${m%%:*}; r=$${m#*:}; l=$${r%%:*}; n=$${r#*:}; \
	  sig=$$(awk -v c="$$o" -v d="  def $$n: " '/^(class|module) /{k=$$2} k==c && index($$0,d)==1{s=substr($$0,length(d)+1); sub(/ # spinel:.*/,"",s); print s}' "$$tmp/eve.rbs"); \
	  [ -n "$$sig" ] && grep -F "\"line\":$$l," "$$tmp/eve.json" | grep -F '"kind":"DefNode"' | grep -F "\"owner\":\"$$o\"" | grep -Fq "\"signature\":\"$$sig\"" || { echo "infer-test: FAIL (--emit-types gave $$o's $$n at line $$l another signature than --emit-rbs's $$sig)"; ok=0; }; \
	done; \
	$(SPINEL) test/infer/emit_types_const_write.rb --emit-types -o "$$tmp/etc.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on emit_types_const_write)"; exit 1; }; \
	grep -q '"kind":"ConstantWriteNode","name":"P1","type":"obj_Pt","rbs":"Pt"' "$$tmp/etc.json" || { echo "infer-test: FAIL (--emit-types: a constant assigned an object has its record)"; ok=0; }; \
	grep -q '"kind":"ConstantWriteNode","name":"S2","type":"obj_S1","rbs":"S1"' "$$tmp/etc.json" || { echo "infer-test: FAIL (--emit-types: a constant assigned a Struct instance has its record)"; ok=0; }; \
	grep -q '"kind":"ConstantWriteNode","name":"S1","type":"class"' "$$tmp/etc.json" && grep -q '"kind":"ConstantWriteNode","name":"K1","type":"class"' "$$tmp/etc.json" || { echo "infer-test: FAIL (--emit-types: a Struct.new or Class.new constant has its record)"; ok=0; }; \
	grep -q '"kind":"ConstantWriteNode","name":"N1","type":"int"' "$$tmp/etc.json" || { echo "infer-test: FAIL (--emit-types: a scalar constant keeps its record)"; ok=0; }; \
	$(SPINEL) test/poly_attr_writer_distinct_family_override.rb --emit-types -o "$$tmp/paf.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on distinct poly attr-writer families)"; ok=0; }; \
	grep -q '"line":17,"col":4,.*"kind":"InstanceVariableReadNode","name":"@params","type":"str_str_hash"' "$$tmp/paf.json" && \
	grep -q '"line":35,"col":4,.*"kind":"InstanceVariableReadNode","name":"@params","type":"str_str_hash"' "$$tmp/paf.json" || { echo "infer-test: FAIL (an unknown writer merged distinct @params families)"; ok=0; }; \
	$(SPINEL) test/obj_join_shared_base.rb --emit-types -o "$$tmp/ojsb.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_shared_base)"; ok=0; }; \
	grep -q '"kind":"DefNode","name":"fit",.*"signature":"(Symbol, Float) -> Model"' "$$tmp/ojsb.json" || { echo "infer-test: FAIL (an answer of two subclasses of one class is typed that class)"; ok=0; }; \
	grep -q '"kind":"InstanceVariableWriteNode","name":"@model","type":"obj_Model"' "$$tmp/ojsb.json" || { echo "infer-test: FAIL (an ivar that holds two subclasses of one class is typed that class)"; ok=0; }; \
	grep -q '"kind":"DefNode","name":"pair",.*"signature":"(Integer) -> Bcf"' "$$tmp/ojsb.json" && grep -q '"kind":"DefNode","name":"far",.*"signature":"(Integer) -> Model"' "$$tmp/ojsb.json" || { echo "infer-test: FAIL (two subclasses join at their nearest shared class)"; ok=0; }; \
	grep -q '"kind":"DefNode","name":"shape",.*"signature":"(Integer) -> Shape"' "$$tmp/ojsb.json" || { echo "infer-test: FAIL (subclasses with an initialize the class lacks are not typed that class)"; ok=0; }; \
	$(SPINEL) test/obj_join_struct_family.rb --emit-types -o "$$tmp/ojsf.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_struct_family)"; ok=0; }; \
	grep -q '"line":10,"col":4,.*"kind":"ArrayNode","type":"poly_array"' "$$tmp/ojsf.json" || { echo "infer-test: FAIL (two subclasses of one Struct joined: a Struct family stays boxed)"; ok=0; }; \
	$(SPINEL) test/obj_join_counter_param.rb --emit-types -o "$$tmp/ojcp.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_counter_param)"; ok=0; }; \
	grep -q '"kind":"InstanceVariableWriteNode","name":"@model","type":"obj_Model"' "$$tmp/ojcp.json" || { echo "infer-test: FAIL (a counter's op-write beside a parameter of its name in another method denied the join)"; ok=0; }; \
	$(SPINEL) test/obj_join_unread_block_param.rb --emit-types -o "$$tmp/ojub.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_unread_block_param)"; ok=0; }; \
	grep -q '"kind":"InstanceVariableWriteNode","name":"@model","type":"obj_Model"' "$$tmp/ojub.json" || { echo "infer-test: FAIL (a block parameter nothing reads, of an iterator on a constant, denied every join)"; ok=0; }; \
	$(SPINEL) test/obj_join_scalar_op_write.rb --emit-types -o "$$tmp/ojso.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_scalar_op_write)"; ok=0; }; \
	grep -q '"kind":"InstanceVariableWriteNode","name":"@model","type":"obj_Model"' "$$tmp/ojso.json" || { echo "infer-test: FAIL (an operator write on a scalar slot the class facts do not follow denied every join)"; ok=0; }; \
	$(SPINEL) test/obj_join_field_io_names.rb --emit-types -o "$$tmp/ojio.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_field_io_names)"; ok=0; }; \
	grep -q '"kind":"InstanceVariableWriteNode","name":"@model","type":"obj_Model"' "$$tmp/ojio.json" || { echo "infer-test: FAIL (ordinary read and write calls boxed the model field)"; ok=0; }; \
	$(SPINEL) test/obj_join_scalar_elem_store.rb --emit-types -o "$$tmp/ojse.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_scalar_elem_store)"; ok=0; }; \
	grep -q '"kind":"InstanceVariableWriteNode","name":"@model","type":"obj_Model"' "$$tmp/ojse.json" || { echo "infer-test: FAIL (a scalar stored into an element or a variable the class facts do not follow denied every join)"; ok=0; }; \
	$(SPINEL) test/obj_join_respond_to_module_method.rb --emit-types -o "$$tmp/ojrm.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_respond_to_module_method)"; ok=0; }; \
	grep -q '"kind":"InstanceVariableWriteNode","name":"@model","type":"obj_Model"' "$$tmp/ojrm.json" || { echo "infer-test: FAIL (a respond_to? or a method lookup on a module denied every join)"; ok=0; }; \
	$(SPINEL) test/obj_join_protocol_subclass.rb --emit-types -o "$$tmp/ojps.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_protocol_subclass)"; ok=0; }; \
	grep -q '"kind":"DefNode","name":"weight",.*"signature":"(Integer) -> untyped"' "$$tmp/ojps.json" && grep -q '"kind":"DefNode","name":"tag",.*"signature":"(Integer) -> untyped"' "$$tmp/ojps.json" && grep -q '"kind":"DefNode","name":"rank",.*"signature":"(Integer) -> untyped"' "$$tmp/ojps.json" || { echo "infer-test: FAIL (two subclasses answering a run-time protocol were joined at their class)"; ok=0; }; \
	$(SPINEL) test/obj_join_object_method_subclass.rb --emit-types -o "$$tmp/ojom.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_object_method_subclass)"; ok=0; }; \
	grep -q '"kind":"DefNode","name":"mk",.*"signature":"(Integer) -> untyped"' "$$tmp/ojom.json" || { echo "infer-test: FAIL (a subclass's own nil? was joined away at its class)"; ok=0; }; \
	$(SPINEL) test/obj_join_element_local.rb --emit-types -o "$$tmp/ojel.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_element_local)"; ok=0; }; \
	grep -q '"kind":"DefNode","name":"mk",.*"signature":"(Integer) -> Coin"' "$$tmp/ojel.json" || { echo "infer-test: FAIL (an element read written into a local denied the join of its Array's classes)"; ok=0; }; \
	grep -q '"line":16,"col":0,.*"kind":"LocalVariableWriteNode","name":"arr","type":"obj_array"' "$$tmp/ojel.json" || { echo "infer-test: FAIL (an Array of two subclasses' objects read back into a local is no object Array)"; ok=0; }; \
	grep -q '"line":17,"col":0,.*"kind":"LocalVariableWriteNode","name":"x","type":"obj_Coin"' "$$tmp/ojel.json" || { echo "infer-test: FAIL (an element read back into a local is not typed as the shared class)"; ok=0; }; \
	$(SPINEL) test/obj_join_scalar_elem_op_write.rb --emit-types -o "$$tmp/ojeo.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_scalar_elem_op_write)"; ok=0; }; \
	grep -q '"kind":"InstanceVariableWriteNode","name":"@members","type":"obj_array"' "$$tmp/ojeo.json" || { echo "infer-test: FAIL (an operator write on an element of a Float Array, an Integer Hash or a String Array denied every join)"; ok=0; }; \
	$(SPINEL) test/obj_join_apart_class_push.rb --emit-types -o "$$tmp/ojap.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_apart_class_push)"; ok=0; }; \
	grep -q '"kind":"InstanceVariableWriteNode","name":"@members","type":"obj_array"' "$$tmp/ojap.json" || { echo "infer-test: FAIL (an object of a class apart from the join pushed into another Array denied it)"; ok=0; }; \
	$(SPINEL) test/obj_join_box_push.rb --emit-types -o "$$tmp/ojbp.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_box_push)"; ok=0; }; \
	grep -q '"kind":"InstanceVariableWriteNode","name":"@members","type":"obj_array"' "$$tmp/ojbp.json" || { echo "infer-test: FAIL (a box pushed into another Array denied every join)"; ok=0; }; \
	$(SPINEL) test/obj_join_renarrowed_store.rb --emit-types -o "$$tmp/ojrs.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_renarrowed_store)"; ok=0; }; \
	grep -q '"kind":"InstanceVariableWriteNode","name":"@members","type":"obj_array"' "$$tmp/ojrs.json" || { echo "infer-test: FAIL (a store of a value boxed until the re-narrow denied every join)"; ok=0; }; \
	grep -q '"kind":"InstanceVariableWriteNode","name":"@all","type":"poly_array"' "$$tmp/ojap.json" || { echo "infer-test: FAIL (an object of a class apart from the join pushed into the joined Array left it typed)"; ok=0; }; \
	grep -q '"kind":"InstanceVariableWriteNode","name":"@all","type":"poly_array"' "$$tmp/ojbp.json" || { echo "infer-test: FAIL (a box pushed into the joined Array left it typed)"; ok=0; }; \
	$(SPINEL) test/obj_join_unbuilt_base_call.rb --emit-types -o "$$tmp/ojub2.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_unbuilt_base_call)"; ok=0; }; \
	grep -q '"kind":"InstanceVariableWriteNode","name":"@model","type":"obj_Base"' "$$tmp/ojub2.json" || { echo "infer-test: FAIL (a call only subclasses define, on an element read whose class no code builds, denied the join)"; ok=0; }; \
	$(SPINEL) test/obj_join_unrelated_subclass_call.rb --emit-types -o "$$tmp/ojus.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_unrelated_subclass_call)"; ok=0; }; \
	grep -q '"kind":"InstanceVariableWriteNode","name":"@model","type":"obj_Base"' "$$tmp/ojus.json" || { echo "infer-test: FAIL (a subclass that never reaches the slot, without the call, denied the join of an element read)"; ok=0; }; \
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
	grep -qx 'pe_lib.rb:3: syntax errors found' "$$tmp/pe.err" && grep -qx '    | ^~~ unexpected .*' "$$tmp/pe.err" || { echo "infer-test: FAIL (a parse error is placed, file:line and its underline, through the require map)"; cat "$$tmp/pe.err"; ok=0; }; \
	grep -q '"types": \[' "$$tmp/pe.json" && grep -q '{"file":"pe_lib.rb","line":3,"col":0,"end_line":3,"end_col":3,"severity":"error","message":"unexpected' "$$tmp/pe.json" || { echo "infer-test: FAIL (--emit-types on a parse error writes the errors as diagnostics)"; ok=0; }; \
	$(SPINEL) test/infer/emit_types_sym_proc_columns.rb --emit-types -o "$$tmp/spc.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on emit_types_sym_proc_columns)"; ok=0; }; \
	grep -q '"line":4,"col":34,"end_line":4,"end_col":35,"kind":"RequiredParameterNode","name":"s"' "$$tmp/spc.json" && \
	grep -q '"line":4,"col":19,"end_line":4,"end_col":25,"kind":"BlockNode"' "$$tmp/spc.json" || { echo "infer-test: FAIL (--emit-types: the nodes on a line with &:to_s keep their columns)"; ok=0; }; \
	printf 'p [1, 2].map(&:to_s).join(",") }\n' > "$$tmp/pe2.rb"; \
	$(SPINEL) "$$tmp/pe2.rb" -S >/dev/null 2> "$$tmp/pe2.err"; \
	awk '/^> 1 \| /{a=index($$0,"}")} /^    \| *\^ unexpected/{b=index($$0,"^")} END{exit !(a && a==b)}' "$$tmp/pe2.err" || { echo "infer-test: FAIL (a parse error after &:to_s is placed at its own column)"; cat "$$tmp/pe2.err"; ok=0; }; \
	$(SPINEL) test/infer/emit_types_fields.rb --warn-widen -c -o "$$tmp/ww.c" 2> "$$tmp/ww.err" >/dev/null || { echo "infer-test: FAIL (--warn-widen compiles)"; ok=0; }; \
	test "$$(grep -c ': warning: ' "$$tmp/ww.err")" = 3 && grep -q '^spinel: test/infer/emit_types_fields.rb:6:13: warning: parameter `o` of `dist2` widened to untyped' "$$tmp/ww.err" && grep -q '^spinel: test/infer/emit_types_fields.rb:11:1: warning: the return of `widen` widened' "$$tmp/ww.err" || { echo "infer-test: FAIL (--warn-widen: one warning per widened slot, at the slot, 1-based column)"; cat "$$tmp/ww.err"; ok=0; }; \
	$(SPINEL) test/infer/emit_types_fields.rb -c -o "$$tmp/nw.c" 2>&1 >/dev/null | grep -q ': warning: ' && { echo "infer-test: FAIL (a plain compile stays quiet about widening)"; ok=0; }; \
	$(SPINEL) test/infer/warn_boxed_builtin.rb --warn-boxed-builtin -c -o "$$tmp/wbb.c" 2> "$$tmp/wbb.err" >/dev/null || { echo "infer-test: FAIL (--warn-boxed-builtin compiles)"; ok=0; }; \
	test "$$(grep -c ': warning: ' "$$tmp/wbb.err")" = 4 && grep -q '^spinel: test/infer/warn_boxed_builtin.rb:3:3: warning: builtin `values_at` called on a boxed receiver (nil | Array\[Integer\])' "$$tmp/wbb.err" && grep -q '^spinel: test/infer/warn_boxed_builtin.rb:7:1: warning: builtin `step` called on a boxed receiver (Integer | Range\[String\])' "$$tmp/wbb.err" && grep -q '^spinel: test/infer/warn_boxed_builtin.rb:10:1: warning: builtin `store` called on a boxed receiver (Hash\[untyped, untyped\] | Symbol)' "$$tmp/wbb.err" && grep -q '^spinel: test/infer/warn_boxed_builtin.rb:2:5: note: written `nil` is nil' "$$tmp/wbb.err" || { echo "infer-test: FAIL (--warn-boxed-builtin: one warning per boxed builtin call, at the call, with the receiver's kinds and why; none for a typed receiver or an Object method)"; cat "$$tmp/wbb.err"; ok=0; }; \
	$(SPINEL) test/infer/warn_boxed_builtin.rb -c -o "$$tmp/wbn.c" 2>&1 >/dev/null | grep -q ': warning: ' && { echo "infer-test: FAIL (a plain compile stays quiet about boxed builtin calls)"; ok=0; }; \
	cmp -s "$$tmp/wbb.c" "$$tmp/wbn.c" || { echo "infer-test: FAIL (--warn-boxed-builtin leaves the C as it was)"; ok=0; }; \
	$(SPINEL) test/infer/warn_boxed_builtin.rb --warn-boxed-builtin --emit-types -o "$$tmp/wbb.json" >/dev/null 2>&1 && grep -q '"kind":"boxed_builtin","method":"values_at","receiver_kinds":\["nil","Array\[Integer\]"\]' "$$tmp/wbb.json" || { echo "infer-test: FAIL (--warn-boxed-builtin: the same calls in the --emit-types diagnostics)"; ok=0; }; \
	$(SPINEL) test/infer/warn_conditional_def.rb --warn-conditional-def -c -o "$$tmp/wcd.c" 2>&1 >/dev/null | grep "^spinel: " > "$$tmp/wcd.err" || { echo "infer-test: FAIL (--warn-conditional-def compiles)"; ok=0; }; \
	cmp -s "$$tmp/wcd.err" test/infer/warn_conditional_def.warnings || { echo "infer-test: FAIL (--warn-conditional-def: one warning per definition the run decides, at the definition, with what holds it; none for one that runs once as the program loads)"; diff test/infer/warn_conditional_def.warnings "$$tmp/wcd.err"; ok=0; }; \
	$(SPINEL) test/infer/warn_conditional_def.rb -c -o "$$tmp/wcn.c" 2>&1 >/dev/null | grep -q ': warning: ' && { echo "infer-test: FAIL (a plain compile stays quiet about conditional definitions)"; ok=0; }; \
	cmp -s "$$tmp/wcd.c" "$$tmp/wcn.c" || { echo "infer-test: FAIL (--warn-conditional-def leaves the C as it was)"; ok=0; }; \
	$(SPINEL) test/infer/warn_conditional_def.rb --warn-conditional-def --no-line-map -c -o "$$tmp/wcl.c" 2>&1 >/dev/null | grep "^spinel: " | cmp -s - test/infer/warn_conditional_def.warnings && ! grep -q '^#line' "$$tmp/wcl.c" || { echo "infer-test: FAIL (--warn-conditional-def places its warnings under --no-line-map and leaves it on)"; ok=0; }; \
	$(SPINEL) test/infer/warn_conditional_def.rb --warn-conditional-def --emit-types -o "$$tmp/wcd.json" >/dev/null 2>&1 && awk -F'"' '$$20 == "conditional_def" { sub(/^Spinel: /, "", $$32); printf "spinel: %s:%d:%d: warning: %s: the run decides what it defines, not the compiler\n", $$4, substr($$7, 2), substr($$9, 2) + 1, $$32; if ($$44 == "role") printf "spinel: %s:%d:%d: note: %s holds it\n", $$38, substr($$41, 2), substr($$43, 2) + 1, $$46 }' "$$tmp/wcd.json" | cmp -s - test/infer/warn_conditional_def.warnings && grep -q '"kind":"conditional_def","when":"condition","definition":"class Late"' "$$tmp/wcd.json" || { echo "infer-test: FAIL (--warn-conditional-def: the same definitions in the --emit-types diagnostics)"; ok=0; }; \
	$(SPINEL) test/infer/emit_types_fields.rb --warn-widen --no-line-map -c -o "$$tmp/ww2.c" 2>&1 >/dev/null | grep -q '^spinel: test/infer/emit_types_fields.rb:6:13: warning' || { echo "infer-test: FAIL (--warn-widen places past --no-line-map)"; ok=0; }; \
	$(SPINEL) test/defined_guard_and_quiet.rb -c -o "$$tmp/dgq.c" 2>&1 >/dev/null | grep -q 'defined nowhere' && { echo "infer-test: FAIL (a constant behind a false defined? guard on the left of && warned)"; ok=0; }; \
	printf 'Here = 1\np(defined?(::Here) && ::Lost)\n' > "$$tmp/dgw.rb"; \
	$(SPINEL) "$$tmp/dgw.rb" -c -o "$$tmp/dgw.c" 2>&1 >/dev/null | grep -q 'uninitialized constant Lost: defined nowhere' || { echo "infer-test: FAIL (a missing constant behind a true defined? guard stays warned)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_prepend_shadow.rb --emit-rbs -o "$$tmp/eps.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_prepend_shadow)"; ok=0; }; \
	[ "$$(grep -c 'def speak:' "$$tmp/eps.rbs")" = 2 ] && ! grep -q 'def __prep [0-9]' "$$tmp/eps.rbs" || { echo "infer-test: FAIL (--emit-rbs declared a prepend's hidden copy)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_prepend_copy_name.rb --emit-rbs -o "$$tmp/epc.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_prepend_copy_name)"; ok=0; }; \
	[ "$$(grep -c 'def speak:' "$$tmp/epc.rbs")" = 2 ] && grep -q 'def `__prep 0 speak`' "$$tmp/epc.rbs" && ! grep -q 'def __prep 1 speak' "$$tmp/epc.rbs" || { echo "infer-test: FAIL (--emit-rbs left out a method named like a prepend's hidden copy, or declared the copy)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_synth_names.rb --emit-rbs -o "$$tmp/esn.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_synth_names)"; ok=0; }; \
	! grep -Eq '^  def (self\.)?(__|[^:]*[# ])' "$$tmp/esn.rbs" && [ "$$(grep -c '^  def ' "$$tmp/esn.rbs")" = 8 ] || { echo "infer-test: FAIL (--emit-rbs declared a method the compiler made, or left out one of the program's)"; cat "$$tmp/esn.rbs"; ok=0; }; \
	mkdir -p "$$tmp/esnsig" && cp "$$tmp/esn.rbs" "$$tmp/esnsig/" && $(SPINEL) test/infer/emit_rbs_synth_names.rb --rbs "$$tmp/esnsig" -c -o "$$tmp/esn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (--rbs refused emit_rbs_synth_names's own --emit-rbs)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_struct_shape.rb --emit-rbs -o "$$tmp/ess.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_struct_shape)"; ok=0; }; \
	grep -qF 'def self.new: (?Integer, ?Integer) -> instance | (?x: Integer, ?y: Integer) -> instance' "$$tmp/ess.rbs" && grep -qF 'def self.new: (?name: String) -> instance' "$$tmp/ess.rbs" && grep -qF 'def self.new: (Integer, Integer) -> instance | (l: Integer, r: Integer) -> instance' "$$tmp/ess.rbs" && [ "$$(grep -c 'def self.new' "$$tmp/ess.rbs")" = 3 ] && ! grep -q 'def each' "$$tmp/ess.rbs" || { echo "infer-test: FAIL (--emit-rbs left out a Struct's or a Data's new, or wrote the iterators it inherits from Struct)"; cat "$$tmp/ess.rbs"; ok=0; }; \
	mkdir -p "$$tmp/esssig" && cp "$$tmp/ess.rbs" "$$tmp/esssig/" && $(SPINEL) test/infer/emit_rbs_struct_shape.rb --rbs "$$tmp/esssig" -o "$$tmp/ess" >/dev/null 2>&1 && "$$tmp/ess" > "$$tmp/ess.out" 2>&1 && cmp -s "$$tmp/ess.out" test/infer/emit_rbs_struct_shape.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_struct_shape's own --emit-rbs did not run as the program)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_reads_back.rb --emit-rbs -o "$$tmp/erb.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_reads_back)"; ok=0; }; \
	! grep -q '::::' "$$tmp/erb.rbs" && grep -qx 'class A::Item' "$$tmp/erb.rbs" && grep -qx 'class B::Item' "$$tmp/erb.rbs" && ! grep -q 'def __enum' "$$tmp/erb.rbs" && [ "$$(grep -c 'def add:' "$$tmp/erb.rbs")" = 1 ] && grep -q 'self.@origin:' "$$tmp/erb.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote A::::Item or left A::Item out, a helper method, a def per version, or a class object's ivar as an instance's)"; ok=0; }; \
	grep -q '^module A$$' "$$tmp/erb.rbs" && ! grep -q '^class A$$' "$$tmp/erb.rbs" || { echo "infer-test: FAIL (--emit-rbs declared a module as a class)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_return_union_once.rb --emit-rbs -o "$$tmp/ero.rbs" >/dev/null 2>&1 && grep -q '^  def run: () ?{ (Integer) -> untyped } -> untyped$$' "$$tmp/ero.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote a return of two kinds RBS spells alike as (untyped | untyped))"; cat "$$tmp/ero.rbs"; ok=0; }; \
	mkdir -p "$$tmp/erbsig" && cp "$$tmp/erb.rbs" "$$tmp/erbsig/" && $(SPINEL) test/infer/emit_rbs_reads_back.rb --rbs "$$tmp/erbsig" -c -o "$$tmp/erb.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (--rbs refused emit_rbs_reads_back's own --emit-rbs)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_overload_shared_shape.rb --emit-rbs -o "$$tmp/eos.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_overload_shared_shape)"; ok=0; }; \
	grep -qF 'def f: (Integer) -> String | (Integer) -> Integer' "$$tmp/eos.rbs" || { echo "infer-test: FAIL (--emit-rbs dropped a version of a method whose shape another method has)"; cat "$$tmp/eos.rbs"; ok=0; }; \
	mkdir -p "$$tmp/eossig" && cp "$$tmp/eos.rbs" "$$tmp/eossig/" && $(SPINEL) test/infer/emit_rbs_overload_shared_shape.rb --rbs "$$tmp/eossig" -o "$$tmp/eos" >/dev/null 2>&1 && "$$tmp/eos" | cmp -s - test/infer/emit_rbs_overload_shared_shape.rb.expected || { echo "infer-test: FAIL (--rbs read back emit_rbs_overload_shared_shape's own --emit-rbs to another answer)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_keyed_classes.rb --emit-rbs -o "$$tmp/ekc.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_keyed_classes)"; ok=0; }; \
	for k in A::Item B::Item A::String Http__Client; do grep -qx "class $$k" "$$tmp/ekc.rbs" || { echo "infer-test: FAIL (--emit-rbs left out $$k, a class the compiler keys apart from its Ruby name)"; ok=0; }; done; \
	mkdir -p "$$tmp/ekcsig" && cp "$$tmp/ekc.rbs" "$$tmp/ekcsig/" && $(SPINEL) test/infer/emit_rbs_keyed_classes.rb --rbs "$$tmp/ekcsig" -c -o "$$tmp/ekc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (--rbs refused emit_rbs_keyed_classes's own --emit-rbs)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_core_superclass.rb --emit-rbs -o "$$tmp/ecs.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_core_superclass)"; ok=0; }; \
	grep -q '^class AppError < RuntimeError$$' "$$tmp/ecs.rbs" && grep -q '^class Store::Missing < KeyError\[untyped, untyped\]$$' "$$tmp/ecs.rbs" && grep -q '^class Wrapped < StandardError$$' "$$tmp/ecs.rbs" && grep -q '^class Gone < Errno::ENOENT$$' "$$tmp/ecs.rbs" && grep -q '^class Late < AppError$$' "$$tmp/ecs.rbs" || { echo "infer-test: FAIL (--emit-rbs left out a core exception superclass)"; cat "$$tmp/ecs.rbs"; ok=0; }; \
	mkdir -p "$$tmp/ecssig" && cp "$$tmp/ecs.rbs" "$$tmp/ecssig/" && $(SPINEL) test/infer/emit_rbs_core_superclass.rb --rbs "$$tmp/ecssig" -c -o "$$tmp/ecs.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (--rbs refused emit_rbs_core_superclass's own --emit-rbs)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_mixins.rb --emit-rbs -o "$$tmp/emx.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_mixins)"; ok=0; }; \
	grep -q '^  include Comparable$$' "$$tmp/emx.rbs" && grep -q '^  include Shop::Named$$' "$$tmp/emx.rbs" && grep -q '^  prepend Loud$$' "$$tmp/emx.rbs" && grep -q '^  extend Maker$$' "$$tmp/emx.rbs" && grep -q '^  include Enumerable\[untyped\]$$' "$$tmp/emx.rbs" || { echo "infer-test: FAIL (--emit-rbs left out a module a class includes, prepends or extends)"; cat "$$tmp/emx.rbs"; ok=0; }; \
	mkdir -p "$$tmp/emxsig" && cp "$$tmp/emx.rbs" "$$tmp/emxsig/" && $(SPINEL) test/infer/emit_rbs_mixins.rb --rbs "$$tmp/emxsig" -c -o "$$tmp/emx.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (--rbs refused emit_rbs_mixins's own --emit-rbs)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_module_copies.rb --emit-rbs -o "$$tmp/emc.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_module_copies)"; ok=0; }; \
	grep -q '^  def run: (bool) -> Integer?$$' "$$tmp/emc.rbs" && grep -q '^  def name_of: (Integer) -> untyped$$' "$$tmp/emc.rbs" || { echo "infer-test: FAIL (--emit-rbs declared a module's method with its own body's type, not what its includers' copies run)"; cat "$$tmp/emc.rbs"; ok=0; }; \
	mkdir -p "$$tmp/emcsig" && cp "$$tmp/emc.rbs" "$$tmp/emcsig/" && $(SPINEL) test/infer/emit_rbs_module_copies.rb --rbs "$$tmp/emcsig" -o "$$tmp/emc" >/dev/null 2>&1 && "$$tmp/emc" | cmp -s - test/infer/emit_rbs_module_copies.rb.expected || { echo "infer-test: FAIL (--rbs read back emit_rbs_module_copies's own --emit-rbs to another answer)"; ok=0; }; \
	rm -rf "$$tmp/eacsig" && mkdir -p "$$tmp/eacsig" && $(SPINEL) test/infer/emit_rbs_anon_class.rb --emit-rbs -o "$$tmp/eacsig/eac.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_anon_class)"; ok=0; }; \
	grep -qx 'class Dyn' "$$tmp/eacsig/eac.rbs" && grep -q '^class Record < Struct\[untyped\]$$' "$$tmp/eacsig/eac.rbs" && grep -q '^  def mk: () -> untyped' "$$tmp/eacsig/eac.rbs" && ! grep -q 'SpinelAnonClass' "$$tmp/eacsig/eac.rbs" || { echo "infer-test: FAIL (--emit-rbs declared a Class.new class by the compiler's SpinelAnonClass name, not the constant that names it)"; cat "$$tmp/eacsig/eac.rbs"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_anon_class.rb --rbs "$$tmp/eacsig" -o "$$tmp/eac" >/dev/null 2>&1 && "$$tmp/eac" > "$$tmp/eac.out" 2>&1 && cmp -s "$$tmp/eac.out" test/infer/emit_rbs_anon_class.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_anon_class's own --emit-rbs did not run as the program)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_attrs.rb --emit-rbs -o "$$tmp/eat.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_attrs)"; ok=0; }; \
	grep -q '^  attr_accessor x: Integer$$' "$$tmp/eat.rbs" && grep -q '^  attr_reader y: Float$$' "$$tmp/eat.rbs" && grep -q '^  attr_writer tag: String$$' "$$tmp/eat.rbs" && ! grep -q 'attr_reader size' "$$tmp/eat.rbs" || { echo "infer-test: FAIL (--emit-rbs left out an attr, or wrote one the class also defs)"; cat "$$tmp/eat.rbs"; ok=0; }; \
	mkdir -p "$$tmp/eatsig" && cp "$$tmp/eat.rbs" "$$tmp/eatsig/" && $(SPINEL) test/infer/emit_rbs_attrs.rb --rbs "$$tmp/eatsig" -c -o "$$tmp/eat.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (--rbs refused emit_rbs_attrs's own --emit-rbs)"; ok=0; }; \
	if [ -f "$(RBS_INC)/rbs/parser.h" ]; then \
	mkdir -p "$$tmp/esd" && cp test/infer/emit_rbs_skips_declared/hand.rbs "$$tmp/esd/" && \
	$(SPINEL) test/infer/emit_rbs_skips_declared.rb --rbs "$$tmp/esd" --emit-rbs -o "$$tmp/esd/generated.rbs" >/dev/null 2>&1 && cp "$$tmp/esd/generated.rbs" "$$tmp/esd1.rbs" && \
	$(SPINEL) test/infer/emit_rbs_skips_declared.rb --rbs "$$tmp/esd" --emit-rbs -o "$$tmp/esd/generated.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_skips_declared)"; ok=0; }; \
	! grep -Eq '^  (def (twice|label|self\.origin)|@y|self\.@made|attr_(reader|accessor) x):' "$$tmp/esd/generated.rbs" && grep -q '^  def half:' "$$tmp/esd/generated.rbs" && grep -q '^  attr_writer x: Integer$$' "$$tmp/esd/generated.rbs" && grep -q '^  def sum:' "$$tmp/esd/generated.rbs" && cmp -s "$$tmp/esd1.rbs" "$$tmp/esd/generated.rbs" || { echo "infer-test: FAIL (--emit-rbs declared a member a --rbs file declares, or left out one no file declares, or read its own earlier output as one)"; cat "$$tmp/esd/generated.rbs"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_skips_declared.rb --rbs "$$tmp/esd" -o "$$tmp/esd.bin" >/dev/null 2>&1 && "$$tmp/esd.bin" | cmp -s - test/infer/emit_rbs_skips_declared.rb.expected || { echo "infer-test: FAIL (--rbs refused emit_rbs_skips_declared's --emit-rbs beside the file it was generated with)"; ok=0; }; \
	else echo "infer-test: emit_rbs_skips_declared skipped (no rbs parser)"; fi; \
	mkdir -p "$$tmp/esasig" && $(SPINEL) test/infer/emit_rbs_singleton_attrs.rb --emit-rbs -o "$$tmp/esasig/esa.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_singleton_attrs)"; ok=0; }; \
	grep -q '^  attr_accessor self.level: Integer$$' "$$tmp/esasig/esa.rbs" && grep -q '^  attr_reader self.mode: String$$' "$$tmp/esasig/esa.rbs" && grep -q '^  attr_writer self.tag: String$$' "$$tmp/esasig/esa.rbs" && ! grep -q 'attr_reader self.size' "$$tmp/esasig/esa.rbs" && [ "$$(grep -c 'attr_' "$$tmp/esasig/esa.rbs")" = 3 ] || { echo "infer-test: FAIL (--emit-rbs left out a class << self attr, wrote one the class also defs, or wrote a subclass's inherited one)"; cat "$$tmp/esasig/esa.rbs"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_singleton_attrs.rb --rbs "$$tmp/esasig" -o "$$tmp/esa" >/dev/null 2>&1 && "$$tmp/esa" > "$$tmp/esa.out" 2>&1 && cmp -s "$$tmp/esa.out" test/infer/emit_rbs_singleton_attrs.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_singleton_attrs's own --emit-rbs did not run as the program)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_builtin_superclass.rb --emit-rbs -o "$$tmp/ebs.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_builtin_superclass)"; ok=0; }; \
	grep -q '^class Stack < Array\[untyped\]$$' "$$tmp/ebs.rbs" && grep -q '^class Table < Hash\[untyped, untyped\]$$' "$$tmp/ebs.rbs" && grep -q '^class Name < String$$' "$$tmp/ebs.rbs" && grep -q '^class Span < Range\[untyped\]$$' "$$tmp/ebs.rbs" && grep -q '^class Blank < BasicObject$$' "$$tmp/ebs.rbs" && grep -q '^class Box$$' "$$tmp/ebs.rbs" && grep -q '^class Point < Struct\[untyped\]$$' "$$tmp/ebs.rbs" && grep -q '^class Pair < Data$$' "$$tmp/ebs.rbs" || { echo "infer-test: FAIL (--emit-rbs left out a core superclass that is no exception)"; cat "$$tmp/ebs.rbs"; ok=0; }; \
	rm -rf "$$tmp/ebssig" && mkdir -p "$$tmp/ebssig" && cp "$$tmp/ebs.rbs" "$$tmp/ebssig/" && $(SPINEL) test/infer/emit_rbs_builtin_superclass.rb --rbs "$$tmp/ebssig" -o "$$tmp/ebs" >/dev/null 2>&1 && "$$tmp/ebs" > "$$tmp/ebs.out" 2>&1 && cmp -s "$$tmp/ebs.out" test/infer/emit_rbs_builtin_superclass.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_builtin_superclass's own --emit-rbs did not run as the program)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_non_ascii_names.rb --emit-rbs -o "$$tmp/ena.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_non_ascii_names)"; ok=0; }; \
	grep -q '^  def `caf' "$$tmp/ena.rbs" && grep -q '^  def self.`th' "$$tmp/ena.rbs" && ! grep -q '@' "$$tmp/ena.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote a method name past ASCII bare, or an ivar RBS cannot spell)"; ok=0; }; \
	rm -rf "$$tmp/einsig" && mkdir -p "$$tmp/einsig" && $(SPINEL) test/infer/emit_rbs_ivar_names.rb --emit-rbs -o "$$tmp/einsig/ein.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_ivar_names)"; ok=0; }; \
	! grep -q '@ok' "$$tmp/einsig/ein.rbs" && grep -q '^  @count: Integer$$' "$$tmp/einsig/ein.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote an ivar RBS cannot spell, @ok?, or left out one it can)"; cat "$$tmp/einsig/ein.rbs"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_ivar_names.rb --rbs "$$tmp/einsig" -o "$$tmp/ein" >/dev/null 2>&1 && "$$tmp/ein" > "$$tmp/ein.out" 2>&1 && cmp -s "$$tmp/ein.out" test/infer/emit_rbs_ivar_names.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_ivar_names's own --emit-rbs did not run as the program)"; ok=0; }; \
	grep -q '^  def initialize: (Integer) -> void$$' "$$tmp/erb.rbs" || { echo "infer-test: FAIL (--emit-rbs gave initialize the type of its last expression, not void)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_program_helper_names.rb --emit-rbs -o "$$tmp/eph.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_program_helper_names)"; ok=0; }; \
	[ "$$(grep -Ec '^  def __(int|flt|cmp|mon|enum)_' "$$tmp/eph.rbs")" = 6 ] && ! grep -q '__[0-9]' "$$tmp/eph.rbs" || { echo "infer-test: FAIL (--emit-rbs left out a method of the program named like a helper, or declared a helper)"; cat "$$tmp/eph.rbs"; ok=0; }; \
	mkdir -p "$$tmp/enusig" && $(SPINEL) test/infer/emit_rbs_non_utf8_names.rb --emit-rbs -o "$$tmp/enusig/enu.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_non_utf8_names)"; ok=0; }; \
	[ "$$(grep -c '^  def ' "$$tmp/enusig/enu.rbs")" = 1 ] && grep -q '^  def count: () -> Integer$$' "$$tmp/enusig/enu.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote a method name that is not UTF-8, or left out one that is)"; cat "$$tmp/enusig/enu.rbs"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_non_utf8_names.rb --rbs "$$tmp/enusig" -o "$$tmp/enu" >/dev/null 2>&1 && "$$tmp/enu" > "$$tmp/enu.out" 2>&1 && cmp -s "$$tmp/enu.out" test/infer/emit_rbs_non_utf8_names.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_non_utf8_names's own --emit-rbs did not run as the program)"; ok=0; }; \
	$(SPINEL) test/infer/poly_call_refused_arm_answers_nothing.rb --emit-rbs -o "$$tmp/pra.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on poly_call_refused_arm_answers_nothing)"; ok=0; }; \
	grep -q '^  @value: Integer$$' "$$tmp/pra.rbs" || { echo "infer-test: FAIL (a poly call took the return of a method that cannot take its arguments: @value is not Integer)"; ok=0; }; \
	rm -rf "$$tmp/eassig" && mkdir -p "$$tmp/eassig" && $(SPINEL) test/infer/emit_rbs_anon_struct_type.rb --emit-rbs -o "$$tmp/eassig/eas.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_anon_struct_type)"; ok=0; }; \
	grep -q '^  def mk: () -> untyped$$' "$$tmp/eassig/eas.rbs" && ! grep -q 'StructAnon' "$$tmp/eassig/eas.rbs" || { echo "infer-test: FAIL (--emit-rbs named an anonymous Struct by the compiler's StructAnon_ name)"; cat "$$tmp/eassig/eas.rbs"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_anon_struct_type.rb --rbs "$$tmp/eassig" -o "$$tmp/eas" >/dev/null 2>&1 && "$$tmp/eas" > "$$tmp/eas.out" 2>&1 && cmp -s "$$tmp/eas.out" test/infer/emit_rbs_anon_struct_type.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_anon_struct_type's own --emit-rbs did not run as the program)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_param_kinds.rb --emit-rbs -o "$$tmp/epk.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_param_kinds)"; ok=0; }; \
	grep -q '^  def g: (Integer, ?Integer, \*untyped, k: Integer, ?j: String, \*\*untyped) ?{ (\*untyped) -> untyped } -> Integer' "$$tmp/epk.rbs" && grep -q '^  def h: () ?{ (Integer) -> untyped } -> Integer$$' "$$tmp/epk.rbs" && grep -q '^  def lead: (?Integer, Integer) -> Integer$$' "$$tmp/epk.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote an optional, rest, keyword or block parameter as a required positional)"; cat "$$tmp/epk.rbs"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_yield_types.rb --emit-rbs -o "$$tmp/eyt.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_yield_types)"; ok=0; }; \
	grep -q '^  def run_twice: () ?{ (Integer) -> untyped } -> untyped$$' "$$tmp/eyt.rbs" && grep -q '^  def pair: (Hash\[String, Integer\]) ?{ (String, Integer) -> untyped } -> Hash\[String, Integer\]$$' "$$tmp/eyt.rbs" && grep -q '^  def same: () ?{ (Integer) -> untyped } -> Integer$$' "$$tmp/eyt.rbs" || { echo "infer-test: FAIL (--emit-rbs left out the types a method yields, or gave a method answering its block's value one call site's type)"; cat "$$tmp/eyt.rbs"; ok=0; }; \
	rm -rf "$$tmp/rtsig" && mkdir -p "$$tmp/rtsig" && cp "$$tmp/eyt.rbs" "$$tmp/rtsig/" && $(SPINEL) test/infer/emit_rbs_yield_types.rb --rbs "$$tmp/rtsig" -o "$$tmp/rt" >/dev/null 2>&1 && "$$tmp/rt" > "$$tmp/rt.out" 2>&1 && cmp -s "$$tmp/rt.out" test/infer/emit_rbs_yield_types.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_yield_types's own --emit-rbs did not run as the program)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_quoted_names.rb --emit-rbs -o "$$tmp/eqn.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_quoted_names)"; ok=0; }; \
	grep -q '^  def `foo-bar`:' "$$tmp/eqn.rbs" && grep -q '^  def `9lives`:' "$$tmp/eqn.rbs" && grep -q '^  def <=>:' "$$tmp/eqn.rbs" && grep -q '^  def size=:' "$$tmp/eqn.rbs" && grep -q '^  def ok?:' "$$tmp/eqn.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote a name RBS cannot spell bare, or quoted one it can)"; cat "$$tmp/eqn.rbs"; ok=0; }; \
	mkdir -p "$$tmp/eunsig" && $(SPINEL) test/infer/emit_rbs_unquotable_names.rb --emit-rbs -o "$$tmp/eunsig/eun.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_unquotable_names)"; ok=0; }; \
	[ "$$(grep -c '^  def ' "$$tmp/eunsig/eun.rbs")" = 2 ] && grep -q '^  def `a$$' "$$tmp/eunsig/eun.rbs" && grep -q '^  def count: () -> Integer$$' "$$tmp/eunsig/eun.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote a method name RBS cannot write, or left out one it can)"; cat "$$tmp/eunsig/eun.rbs"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_unquotable_names.rb --rbs "$$tmp/eunsig" -o "$$tmp/eun" >/dev/null 2>&1 && "$$tmp/eun" > "$$tmp/eun.out" 2>&1 && cmp -s "$$tmp/eun.out" test/infer/emit_rbs_unquotable_names.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_unquotable_names's own --emit-rbs did not run as the program)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_object_once.rb --emit-rbs -o "$$tmp/eoo.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_object_once)"; ok=0; }; \
	[ "$$(grep -c '^class Object$$' "$$tmp/eoo.rbs")" = 1 ] && [ "$$(grep -c 'def label:' "$$tmp/eoo.rbs")" = 1 ] && [ "$$(grep -c 'def shout:' "$$tmp/eoo.rbs")" = 1 ] || { echo "infer-test: FAIL (--emit-rbs wrote Object's methods in two blocks, or a def of Object's twice)"; cat "$$tmp/eoo.rbs"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_generic_reopen.rb --emit-rbs -o "$$tmp/egr.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_generic_reopen)"; ok=0; }; \
	grep -q '^class Array\[unchecked out E\]$$' "$$tmp/egr.rbs" && grep -q '^class Hash\[unchecked out K, unchecked out V\]$$' "$$tmp/egr.rbs" && grep -q '^class Range\[out E\]$$' "$$tmp/egr.rbs" || { echo "infer-test: FAIL (--emit-rbs reopened a generic core class without the type parameters the core declares)"; cat "$$tmp/egr.rbs"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_argf.rb --emit-rbs -o "$$tmp/eag.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_argf)"; ok=0; }; \
	grep -q '^  def src: () -> RBS::Unnamed::ARGFClass$$' "$$tmp/eag.rbs" && ! grep -q 'ARGF$$\|(ARGF)' "$$tmp/eag.rbs" || { echo "infer-test: FAIL (--emit-rbs typed ARGF as ARGF, which RBS has no type of)"; cat "$$tmp/eag.rbs"; ok=0; }; \
	mkdir -p "$$tmp/emf" && $(SPINEL) test/infer/emit_rbs_module_file.rb --emit-rbs -o "$$tmp/emf/emf.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_module_file)"; ok=0; }; \
	grep -q '^  def name_of: (Module) -> String$$' "$$tmp/emf/emf.rbs" && grep -q '^  def open_self: () -> File$$' "$$tmp/emf/emf.rbs" && grep -q '^  def out: (bool) -> IO$$' "$$tmp/emf/emf.rbs" || { echo "infer-test: FAIL (--emit-rbs typed a module as a Class, a File as an IO, or an IO as a File)"; cat "$$tmp/emf/emf.rbs"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_module_file.rb --rbs "$$tmp/emf" -o "$$tmp/emf/rt" >/dev/null 2>&1 && "$$tmp/emf/rt" 2>&1 | cmp -s - test/infer/emit_rbs_module_file.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_module_file's own --emit-rbs did not run as the program)"; ok=0; }; \
	mkdir -p "$$tmp/ekt" && $(SPINEL) test/infer/emit_rbs_kind_two_classes.rb --emit-rbs -o "$$tmp/ekt/ekt.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_kind_two_classes)"; ok=0; }; \
	grep -q '^  def st: () -> (IO | File::Stat)$$' "$$tmp/ekt/ekt.rbs" && grep -q '^  def err: () -> (IO | File::Stat)$$' "$$tmp/ekt/ekt.rbs" && grep -q '^  def um: () -> (Method | UnboundMethod)$$' "$$tmp/ekt/ekt.rbs" && grep -q '^  def bm: () -> (Method | UnboundMethod)$$' "$$tmp/ekt/ekt.rbs" || { echo "infer-test: FAIL (--emit-rbs typed a value that may be a File::Stat as an IO, or an UnboundMethod as a Method)"; cat "$$tmp/ekt/ekt.rbs"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_kind_two_classes.rb --rbs "$$tmp/ekt" -o "$$tmp/ekt/rt" >/dev/null 2>&1 && "$$tmp/ekt/rt" 2>&1 | cmp -s - test/infer/emit_rbs_kind_two_classes.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_kind_two_classes's own --emit-rbs did not run as the program)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_nullable.rb --emit-rbs -o "$$tmp/enl.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_nullable)"; ok=0; }; \
	grep -q 'def find: (Array\[Integer\], Integer) -> Integer?$$' "$$tmp/enl.rbs" && grep -q 'def name_at: (Array\[String\], Integer) -> String?$$' "$$tmp/enl.rbs" && grep -q 'def size_of: (Array\[Integer\]) -> Integer$$' "$$tmp/enl.rbs" && grep -q 'def label: (?Integer?, ?k: Integer?) -> String$$' "$$tmp/enl.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote a value that may be nil without ?, or one that cannot be nil with it)"; cat "$$tmp/enl.rbs"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_nullable_elements.rb --emit-rbs -o "$$tmp/ene.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_nullable_elements)"; ok=0; }; \
	grep -q 'def total: (Array\[Float?\]) -> ' "$$tmp/ene.rbs" && grep -q 'def count: (Array\[String?\]) -> Integer$$' "$$tmp/ene.rbs" && grep -q 'def holed: () -> Array\[Integer?\]$$' "$$tmp/ene.rbs" && grep -q 'def plain: (Array\[Integer\]) -> Integer$$' "$$tmp/ene.rbs" && grep -q '^  @names: Array\[String?\]$$' "$$tmp/ene.rbs" && grep -q 'attr_reader names: Array\[String?\]$$' "$$tmp/ene.rbs" && grep -q '^  attr_reader values: Array\[Integer?\]$$' "$$tmp/ene.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote an Array element that may be nil without ?, or one that cannot be nil with it)"; cat "$$tmp/ene.rbs"; ok=0; }; \
	mkdir -p "$$tmp/enesig" && cp "$$tmp/ene.rbs" "$$tmp/enesig/" && $(SPINEL) test/infer/emit_rbs_nullable_elements.rb --rbs "$$tmp/enesig" -o "$$tmp/ene" >/dev/null 2>&1 && "$$tmp/ene" | cmp -s - test/infer/emit_rbs_nullable_elements.rb.expected || { echo "infer-test: FAIL (--rbs read back emit_rbs_nullable_elements's own --emit-rbs to another answer)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_uncalled_methods.rb --emit-rbs -o "$$tmp/eum.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_uncalled_methods)"; ok=0; }; \
	grep -q '^  def unused_reset: ' "$$tmp/eum.rbs" && grep -q '^  def unused_scale: ' "$$tmp/eum.rbs" && grep -q '^  def unused_helper: ' "$$tmp/eum.rbs" && grep -q '^  def self.unused_build: ' "$$tmp/eum.rbs" || { echo "infer-test: FAIL (--emit-rbs left out a method nothing calls)"; cat "$$tmp/eum.rbs"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_uncalled_methods.rb --emit-types -o "$$tmp/eum.json" >/dev/null 2>&1 && [ "$$(grep -c '"kind":"DefNode"' "$$tmp/eum.json")" = 6 ] || { echo "infer-test: FAIL (--emit-types left out the def of a method nothing calls)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_range_float_end.rb --emit-rbs -o "$$tmp/erf.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_range_float_end)"; ok=0; }; \
	grep -q 'def span: (Range\[Integer | Float\]) -> untyped$$' "$$tmp/erf.rbs" && grep -q 'def width: (Range\[Integer | Float\]) -> untyped' "$$tmp/erf.rbs" && grep -q '^  @r: Range\[Integer | Float\]$$' "$$tmp/erf.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote a Range with a Float end as Range[Integer], or a value read from its end as Integer)"; cat "$$tmp/erf.rbs"; ok=0; }; \
	mkdir -p "$$tmp/erfsig" && cp "$$tmp/erf.rbs" "$$tmp/erfsig/" && $(SPINEL) test/infer/emit_rbs_range_float_end.rb --rbs "$$tmp/erfsig" -o "$$tmp/erf" >/dev/null 2>&1 && "$$tmp/erf" | cmp -s - test/infer/emit_rbs_range_float_end.rb.expected || { echo "infer-test: FAIL (--rbs read back emit_rbs_range_float_end's own --emit-rbs to another answer)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_range_constructor.rb --emit-rbs -o "$$tmp/erc.rbs" >/dev/null 2>&1 && \
	  grep -Fxq '  def endpoint: (Range[Integer | Float]) -> untyped' "$$tmp/erc.rbs" && \
	  grep -Fxq '  def extrema: (Range[Integer | Float]) -> untyped' "$$tmp/erc.rbs" && \
	  grep -Fxq '  def tail: (Range[Integer | Float]) -> Array[Integer]' "$$tmp/erc.rbs" || { echo "infer-test: FAIL (--emit-rbs Range.new endpoint readers)"; ok=0; }; \
	if [ -x "$(dir $(SPINEL))spinel_rbs_extract" ]; then \
	  for t in emit_rbs_range_constructor emit_rbs_non_ascii_names emit_rbs_blockless_forward emit_rbs_param_kinds emit_rbs_program_helper_names emit_rbs_quoted_names emit_rbs_prepend_copy_name emit_rbs_object_once emit_rbs_generic_reopen emit_rbs_argf emit_rbs_nullable emit_rbs_uncalled_methods rbs_nested_vs_underscore; do \
	    rm -rf "$$tmp/rtsig" && mkdir -p "$$tmp/rtsig" && $(SPINEL) test/infer/$$t.rb --emit-rbs -o "$$tmp/rtsig/$$t.rbs" >/dev/null 2>&1 && \
	    $(SPINEL) test/infer/$$t.rb --rbs "$$tmp/rtsig" -o "$$tmp/rt" >"$$tmp/rt.err" 2>&1 && ! grep -Fq 'spinel_rbs_extract was not found' "$$tmp/rt.err" && "$$tmp/rt" > "$$tmp/rt.out" 2>&1 && cmp -s "$$tmp/rt.out" test/infer/$$t.rb.expected || { echo "infer-test: FAIL (--rbs with $$t's own --emit-rbs did not run as the program)"; ok=0; }; \
	  done; \
	elif [ -n "$(RBS_EXTRACT_TARGET)" ]; then echo "infer-test: FAIL (spinel_rbs_extract missing beside $(SPINEL))"; ok=0; \
	else echo "infer-test: --emit-rbs round-trip skipped (no rbs parser)"; fi; \
	rm -rf "$$tmp/eavsig" && mkdir -p "$$tmp/eavsig" && $(SPINEL) test/infer/emit_rbs_alias_visibility_cvars.rb --emit-rbs -o "$$tmp/eavsig/eav.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_alias_visibility_cvars)"; ok=0; }; \
	grep -q '^  alias label name$$' "$$tmp/eavsig/eav.rbs" && grep -q '^  alias title name$$' "$$tmp/eavsig/eav.rbs" && grep -q '^  alias self.build self.make$$' "$$tmp/eavsig/eav.rbs" && ! grep -q 'alias greet' "$$tmp/eavsig/eav.rbs" && grep -q '^  private def secret: () -> Integer$$' "$$tmp/eavsig/eav.rbs" && grep -q '^  private def self.inner: () -> Float$$' "$$tmp/eavsig/eav.rbs" && grep -q '^  @@made: Integer$$' "$$tmp/eavsig/eav.rbs" && grep -q '^  @@ratio: Float$$' "$$tmp/eavsig/eav.rbs" || { echo "infer-test: FAIL (--emit-rbs left out an alias, a private or a class variable, or wrote an alias the class also defs)"; cat "$$tmp/eavsig/eav.rbs"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_alias_visibility_cvars.rb --rbs "$$tmp/eavsig" -o "$$tmp/eav" >/dev/null 2>&1 && "$$tmp/eav" > "$$tmp/eav.out" 2>&1 && cmp -s "$$tmp/eav.out" test/infer/emit_rbs_alias_visibility_cvars.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_alias_visibility_cvars's own --emit-rbs did not run as the program)"; ok=0; }; \
	rm -rf "$$tmp/emisig" && mkdir -p "$$tmp/emisig" && $(SPINEL) test/infer/emit_rbs_main_ivars.rb --emit-rbs -o "$$tmp/emisig/emi.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_main_ivars)"; ok=0; }; \
	! grep -q '[Tt]oplevel\|@' "$$tmp/emisig/emi.rbs" && grep -q '^  def label: () -> String$$' "$$tmp/emisig/emi.rbs" || { echo "infer-test: FAIL (--emit-rbs declared main's ivars on a Toplevel class the program does not have)"; cat "$$tmp/emisig/emi.rbs"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_main_ivars.rb --rbs "$$tmp/emisig" -o "$$tmp/emi" >/dev/null 2>&1 && "$$tmp/emi" > "$$tmp/emi.out" 2>&1 && cmp -s "$$tmp/emi.out" test/infer/emit_rbs_main_ivars.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_main_ivars's own --emit-rbs did not run as the program)"; ok=0; }; \
	$(SPINEL) test/infer/emit_types_fields.rb --warn-widen --emit-rbs -o "$$tmp/ww.rbs" 2>&1 >/dev/null | grep -q ': warning: parameter `o` of `dist2`' || { echo "infer-test: FAIL (--warn-widen warns under --emit-rbs too)"; ok=0; }; \
	rm -rf "$$tmp/psosig" && mkdir -p "$$tmp/psosig" && $(SPINEL) test/infer/emit_rbs_program_source_only.rb --emit-rbs -o "$$tmp/psosig/pso.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_program_source_only)"; ok=0; }; \
	! grep -Eq '^(module|class) (Process|Thread|Set::)' "$$tmp/psosig/pso.rbs" && [ "$$(awk '/^class Set/,/^end/' "$$tmp/psosig/pso.rbs" | grep -c '^  def ')" = 1 ] && grep -q '^  @x: Integer$$' "$$tmp/psosig/pso.rbs" && grep -q '^  def twice:' "$$tmp/psosig/pso.rbs" || { echo "infer-test: FAIL (--emit-rbs declared a class or method of Spinel's own Ruby as the program's, or left out the program's own)"; cat "$$tmp/psosig/pso.rbs"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_program_source_only.rb --rbs "$$tmp/psosig" -o "$$tmp/pso" >/dev/null 2>&1 && "$$tmp/pso" 2>&1 | cmp -s - test/infer/emit_rbs_program_source_only.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_program_source_only's own --emit-rbs did not run as the program)"; ok=0; }; \
	grep -q '^spinel: test/infer/emit_types_fields.rb:13:28: note: passed `pts\[0\]` is untyped' "$$tmp/ww.err" && grep -q '^spinel: test/infer/emit_types_fields.rb:12:7: note: from `\[Point.new(1, 2), Point.new(3, 4)\]` is Array\[untyped\] -- born here' "$$tmp/ww.err" || { echo "infer-test: FAIL (--warn-widen: why: an inherited poly is followed to the expression it was born at)"; cat "$$tmp/ww.err"; ok=0; }; \
	grep -q '^spinel: test/infer/emit_types_fields.rb:15:7: note: passed `"s"` is String, where the slot was Integer (two kinds meet: untyped)' "$$tmp/ww.err" && grep -q '^spinel: test/infer/emit_types_fields.rb:14:7: note: and `1` is Integer' "$$tmp/ww.err" || { echo "infer-test: FAIL (--warn-widen: why: two kinds meeting name both call sites)"; cat "$$tmp/ww.err"; ok=0; }; \
	grep -q '"param":"a",.*"why":\[{"file":"test/infer/emit_types_fields.rb","line":15,"col":6,"end_line":15,"end_col":9,"role":"passed","rbs":"String","note":", where the slot was Integer (two kinds meet: untyped)"},{"file":"test/infer/emit_types_fields.rb","line":14,"col":6,"end_line":14,"end_col":7,"role":"and","rbs":"Integer"}\]' "$$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: the widening diagnostic carries its why)"; ok=0; }; \
	$(SPINEL) test/infer/emit_rbs_main_singleton.rb --emit-rbs -o "$$tmp/ems.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_main_singleton)"; ok=0; }; \
	[ "$$(grep -c 'def k:' "$$tmp/ems.rbs")" = 1 ] && grep -q '^  def k: () -> String$$' "$$tmp/ems.rbs" && ! grep -q 'helper' "$$tmp/ems.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote main's def self.k as an Object#k)"; cat "$$tmp/ems.rbs"; ok=0; }; \
	mkdir -p "$$tmp/emssig" && cp "$$tmp/ems.rbs" "$$tmp/emssig/" && $(SPINEL) test/infer/emit_rbs_main_singleton.rb --rbs "$$tmp/emssig" -o "$$tmp/ems" >/dev/null 2>&1 && "$$tmp/ems" | cmp -s - test/infer/emit_rbs_main_singleton.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_main_singleton's own --emit-rbs did not run as the program)"; ok=0; }; \
	$(SPINEL) test/while_mul_keeps_local_kind.rb --warn-widen -c -o "$$tmp/wml.c" 2> "$$tmp/wml.err" >/dev/null || { echo "infer-test: FAIL (compile while_mul_keeps_local_kind)"; cat "$$tmp/wml.err"; ok=0; }; \
	if grep -q ': warning: ' "$$tmp/wml.err"; then echo "infer-test: FAIL (--warn-widen: a local a while multiplies keeps the kind its writes give it)"; cat "$$tmp/wml.err"; ok=0; fi; \
	$(SPINEL) test/array_self_copy_keeps_int.rb --warn-widen -c --no-line-map -o "$$tmp/asc.c" 2> "$$tmp/asc.err" >/dev/null || { echo "infer-test: FAIL (compile array_self_copy_keeps_int)"; cat "$$tmp/asc.err"; ok=0; }; \
	if grep -q ': warning: ' "$$tmp/asc.err" || ! grep -q 'sp_IntArray \* iv_entries;' "$$tmp/asc.c"; then echo "infer-test: FAIL (--warn-widen: an Array ivar of Integers that an element copy of itself writes stays Array[Integer])"; cat "$$tmp/asc.err"; ok=0; fi; \
	$(SPINEL) test/io_write_nonblock_guard_narrow.rb --warn-widen -c --no-line-map -o "$$tmp/iwn.c" 2> "$$tmp/iwn.err" >/dev/null || { echo "infer-test: FAIL (compile io_write_nonblock_guard_narrow)"; cat "$$tmp/iwn.err"; ok=0; }; \
	if grep -q ': warning: ' "$$tmp/iwn.err" || ! grep -q 'sp_int sp_Writer_send_some(' "$$tmp/iwn.c"; then echo "infer-test: FAIL (--warn-widen: IO#write_nonblock guarded against :wait_writable narrows to Integer)"; cat "$$tmp/iwn.err"; ok=0; fi; \
	$(SPINEL) test/io_write_nonblock_wrapper_narrow.rb --warn-widen -c --no-line-map -o "$$tmp/iww.c" 2> "$$tmp/iww.err" >/dev/null || { echo "infer-test: FAIL (compile io_write_nonblock_wrapper_narrow)"; cat "$$tmp/iww.err"; ok=0; }; \
	if [ "$$(grep -c ': warning: ' "$$tmp/iww.err")" != 1 ] || ! grep -q 'warning: the return of `write_piece` widened' "$$tmp/iww.err"; then echo "infer-test: FAIL (--warn-widen: a guarded read of a write_nonblock wrapper's result narrows to Integer, so the parameter it is passed to stays Integer)"; cat "$$tmp/iww.err"; ok=0; fi; \
	$(SPINEL) packages/openssl/test/openssl_write_nonblock_narrow.rb --warn-widen -c --no-line-map -o "$$tmp/iws.c" 2> "$$tmp/iws.err" >/dev/null || { echo "infer-test: FAIL (compile openssl_write_nonblock_narrow)"; cat "$$tmp/iws.err"; ok=0; }; \
	if grep -q 'openssl_write_nonblock_narrow.rb.*: warning: ' "$$tmp/iws.err"; then echo "infer-test: FAIL (--warn-widen: a guarded read of an SSLSocket#write_nonblock result narrows to Integer, so the parameter it is passed to stays Integer)"; cat "$$tmp/iws.err"; ok=0; fi; \
	$(SPINEL) test/io_write_nonblock_guard_one_marker.rb --warn-widen -c --no-line-map -o "$$tmp/iwm.c" 2> "$$tmp/iwm.err" >/dev/null || { echo "infer-test: FAIL (compile io_write_nonblock_guard_one_marker)"; cat "$$tmp/iwm.err"; ok=0; }; \
	if grep -q ': warning: ' "$$tmp/iwm.err" || ! grep -q 'sp_int sp_Sub_send_some(' "$$tmp/iwm.c"; then echo "infer-test: FAIL (--warn-widen: a guard on :wait_writable alone narrows an IO#write_nonblock result)"; cat "$$tmp/iwm.err"; ok=0; fi; \
	for t in io_write_nonblock_guard_no_exit:send_some io_write_nonblock_guard_reassigned:send_some io_write_nonblock_guard_reopened_eq:send_some io_write_nonblock_guard_safe_nav:send_some io_write_nonblock_guard_safe_nav_nilable:go io_write_nonblock_guard_reopen_case_eq:t io_write_nonblock_guard_reopen_def_self_eq:t io_write_nonblock_guard_reopen_is_a:t io_write_nonblock_guard_reopen_integer_eq:t; do \
	  $(SPINEL) test/$${t%%:*}.rb --warn-widen -c --no-line-map -o "$$tmp/iwk.c" 2> "$$tmp/iwk.err" >/dev/null || { echo "infer-test: FAIL (compile $${t%%:*})"; cat "$$tmp/iwk.err"; ok=0; }; \
	  grep -q "the return of \`$${t##*:}\` widened to untyped" "$$tmp/iwk.err" || { echo "infer-test: FAIL (an IO#write_nonblock result with no guard that leaves, a second write, a reopened ==, ===, or is_a?, or a nilable receiver stays boxed; $${t%%:*})"; cat "$$tmp/iwk.err"; ok=0; }; \
	done; \
	$(SPINEL) test/array_alias_shl_user_class.rb --warn-widen -c --no-line-map -o "$$tmp/aasu.c" 2> "$$tmp/aasu.err" >/dev/null || { echo "infer-test: FAIL (compile array_alias_shl_user_class)"; cat "$$tmp/aasu.err"; ok=0; }; \
	if grep -q ': warning: ' "$$tmp/aasu.err" || ! grep -q 'sp_IntArray \* iv_ids;' "$$tmp/aasu.c"; then echo "infer-test: FAIL (--warn-widen: << through a local alias of an empty Array keeps Array[Integer] beside a user <<)"; cat "$$tmp/aasu.err"; ok=0; fi; \
	$(SPINEL) test/masgn_call_tuple_local_targets.rb --warn-widen -c --no-line-map -o "$$tmp/mctl.c" 2> "$$tmp/mctl.err" >/dev/null || { echo "infer-test: FAIL (compile masgn_call_tuple_local_targets)"; cat "$$tmp/mctl.err"; ok=0; }; \
	if grep -q ': warning: ' "$$tmp/mctl.err"; then echo "infer-test: FAIL (--warn-widen: a method's [a, b] of Integer Arrays that only a multiple assignment takes apart is widened)"; cat "$$tmp/mctl.err"; ok=0; fi; \
	$(SPINEL) test/array_or_write_paren_push.rb --warn-widen -c --no-line-map -o "$$tmp/aowp.c" 2> "$$tmp/aowp.err" >/dev/null || { echo "infer-test: FAIL (compile array_or_write_paren_push)"; cat "$$tmp/aowp.err"; ok=0; }; \
	if grep -q ': warning: ' "$$tmp/aowp.err" || ! grep -q 'sp_StrArray \* iv_chunks;' "$$tmp/aowp.c"; then echo "infer-test: FAIL (--warn-widen: a push through (@x ||= []) fills @x as Array[String] beside a user <<)"; cat "$$tmp/aowp.err"; ok=0; fi; \
	$(SPINEL) test/return_tail_array_values.rb --warn-widen -c --no-line-map -o "$$tmp/rtav.c" 2> "$$tmp/rtav.err" >/dev/null || { echo "infer-test: FAIL (compile return_tail_array_values)"; cat "$$tmp/rtav.err"; ok=0; }; \
	if grep -q ': warning: ' "$$tmp/rtav.err"; then echo "infer-test: FAIL (--warn-widen: a method whose last statement is an explicit return of Array values widens)"; cat "$$tmp/rtav.err"; ok=0; fi; \
	$(SPINEL) test/return_tail_nested_array.rb --warn-widen -c --no-line-map -o "$$tmp/rtn.c" 2> "$$tmp/rtn.err" >/dev/null || { echo "infer-test: FAIL (compile return_tail_nested_array)"; cat "$$tmp/rtn.err"; ok=0; }; \
	if grep -q ': warning: ' "$$tmp/rtn.err"; then echo "infer-test: FAIL (--warn-widen: an explicit return that ends a method and answers nested Integer arrays widened)"; cat "$$tmp/rtn.err"; ok=0; fi; \
	$(SPINEL) test/array_self_copy_slice.rb -c --no-line-map -o "$$tmp/asl.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile array_self_copy_slice)"; ok=0; }; \
	if grep -q 'sp_IntArray \* iv_a;' "$$tmp/asl.c" || ! grep -q 'sp_PolyArray \* iv_a;' "$$tmp/asl.c"; then echo "infer-test: FAIL (an Array ivar that a splat or a non-Integer index copies from itself stays Array of untyped)"; ok=0; fi; \
	$(SPINEL) test/array_self_copy_writers.rb -c --no-line-map -o "$$tmp/asw.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile array_self_copy_writers)"; ok=0; }; \
	if [ "$$(grep -c 'sp_PolyArray \* iv_[a-e];' "$$tmp/asw.c")" != 5 ] || ! grep -q 'sp_IntArray \* iv_f;' "$$tmp/asw.c"; then echo "infer-test: FAIL (an Array ivar that unshift, prepend, insert or concat gives a String stays Array of untyped; Integers from the same writers keep Array[Integer])"; ok=0; fi; \
	for t in array_self_copy_reopen_index array_self_copy_reopen_push array_self_copy_prepend_index; do \
	  $(SPINEL) test/$$t.rb -c --no-line-map -o "$$tmp/asr.c" >/dev/null 2>&1 && grep -q 'sp_PolyArray \* iv_a;' "$$tmp/asr.c" || { echo "infer-test: FAIL ($$t: an Array that the program reopens for [] or push stays Array of untyped)"; ok=0; }; \
	done; \
	$(SPINEL) test/array_self_copy_returns_self.rb -c --no-line-map -o "$$tmp/asy.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile array_self_copy_returns_self)"; ok=0; }; \
	if [ "$$(grep -c 'sp_PolyArray \* iv_[a-c];' "$$tmp/asy.c")" != 3 ] || ! grep -q 'sp_IntArray \* iv_d;' "$$tmp/asy.c"; then echo "infer-test: FAIL (an Array ivar whose to_a, itself, to_ary or tap answer is appended to stays Array of untyped; a dropped each, reverse! or clear keeps Array[Integer])"; ok=0; fi; \
	rm -rf "$$tmp/uhsig" && mkdir -p "$$tmp/uhsig" && $(SPINEL) test/infer/rbs_untyped_hash_reads_back.rb --emit-rbs -o "$$tmp/uhsig/uh.rbs" >/dev/null 2>&1 && \
	  $(SPINEL) test/infer/rbs_untyped_hash_reads_back.rb --rbs "$$tmp/uhsig" -o "$$tmp/uh" >/dev/null 2>&1 && "$$tmp/uh" > "$$tmp/uh.out" 2>&1 && cmp -s "$$tmp/uh.out" test/infer/rbs_untyped_hash_reads_back.rb.expected && \
	  $(SPINEL) test/infer/rbs_untyped_hash_reads_back.rb --rbs "$$tmp/uhsig" --emit-rbs -o "$$tmp/uh2.rbs" >/dev/null 2>&1 && cmp -s "$$tmp/uhsig/uh.rbs" "$$tmp/uh2.rbs" || { echo "infer-test: FAIL (--rbs read rbs_untyped_hash_reads_back's own Hash[untyped, untyped] as no Hash: refused, or the next --emit-rbs wrote another signature)"; ok=0; }; \
	$(SPINEL) test/array_or_write_beside_user_shl.rb --warn-widen -c --no-line-map -o "$$tmp/aowu.c" 2> "$$tmp/aowu.err" >/dev/null || { echo "infer-test: FAIL (compile array_or_write_beside_user_shl)"; cat "$$tmp/aowu.err"; ok=0; }; \
	if grep -q ': warning: ' "$$tmp/aowu.err" || ! grep -q 'sp_StrArray \* iv_chunks;' "$$tmp/aowu.c"; then echo "infer-test: FAIL (--warn-widen: @x ||= [] is the Array write that makes @x << v a push beside a user <<)"; cat "$$tmp/aowu.err"; ok=0; fi; \
	$(SPINEL) test/object_array_ivar_dup.rb --warn-widen -c --no-line-map -o "$$tmp/oad.c" 2> "$$tmp/oad.err" >/dev/null || { echo "infer-test: FAIL (compile object_array_ivar_dup)"; cat "$$tmp/oad.err"; ok=0; }; \
	if grep -q ': warning: ' "$$tmp/oad.err" || ! grep -q 'sp_PtrArray \* iv_jobs;' "$$tmp/oad.c"; then echo "infer-test: FAIL (an Array[Transport] instance variable with dup among its uses is an array of pointers)"; cat "$$tmp/oad.err"; ok=0; fi; \
	$(SPINEL) test/object_array_ivar_dup_dest.rb --warn-widen -c --no-line-map -o "$$tmp/oadd.c" 2> "$$tmp/oadd.err" >/dev/null || { echo "infer-test: FAIL (compile object_array_ivar_dup_dest)"; cat "$$tmp/oadd.err"; ok=0; }; \
	if grep -q ': warning: ' "$$tmp/oadd.err" || ! grep -q 'sp_PtrArray \* iv_snap;' "$$tmp/oadd.c" || ! grep -q 'sp_PtrArray \* iv_last;' "$$tmp/oadd.c"; then echo "infer-test: FAIL (an Array[Transport] instance variable that holds a dup of another is an array of pointers)"; cat "$$tmp/oadd.err"; ok=0; fi; \
	$(SPINEL) test/object_array_param_empty_literal.rb -c --no-line-map -o "$$tmp/oape.c" >/dev/null 2> "$$tmp/oape.err" || { echo "infer-test: FAIL (compile object_array_param_empty_literal)"; cat "$$tmp/oape.err"; ok=0; }; \
	if grep -q 'did not converge' "$$tmp/oape.err" || ! grep -q 'sp_PtrArray \* iv_nets;' "$$tmp/oape.c"; then echo "infer-test: FAIL (an empty [] argument beside a changed dup leaves the parameter an array of pointers, and the inference settles)"; cat "$$tmp/oape.err"; ok=0; fi; \
	for t in warn_widen_inject_answered_natively warn_widen_minmax_answered_natively warn_widen_clamp_unemitted_copy warn_widen_initialize_nil_last warn_widen_mutex_synchronize_value warn_widen_include_in_reopening warn_widen_inline_rbs_thread_primitives warn_widen_module_ivar_array warn_widen_empty_module_method; do \
	  $(SPINEL) test/$$t.rb --warn-widen -c -o "$$tmp/wwn.c" 2> "$$tmp/wwn.err" >/dev/null || { echo "infer-test: FAIL (compile $$t)"; cat "$$tmp/wwn.err"; ok=0; }; \
	  if grep -q ': warning: ' "$$tmp/wwn.err"; then echo "infer-test: FAIL (--warn-widen named a slot the C does not hold: a builtin's body no function or splice has, a void initialize's return, a hidden method the program did not write, or a module method copied into its users; $$t)"; cat "$$tmp/wwn.err"; ok=0; fi; \
	  $(SPINEL) test/$$t.rb --emit-types -o "$$tmp/wwn.json" >/dev/null 2>&1 && ! grep -q 'widened to untyped' "$$tmp/wwn.json" || { echo "infer-test: FAIL (--emit-types named a slot the C does not hold; $$t)"; ok=0; }; \
	done; \
	$(SPINEL) test/warn_widen_module_method_once.rb --warn-widen -c -o "$$tmp/wmo.c" 2> "$$tmp/wmo.err" >/dev/null || { echo "infer-test: FAIL (compile warn_widen_module_method_once)"; cat "$$tmp/wmo.err"; ok=0; }; \
	test "$$(grep -c ': warning: ' "$$tmp/wmo.err")" = 2 || { echo "infer-test: FAIL (--warn-widen warned about a module method once for each including class: one warning per slot, at the def)"; cat "$$tmp/wmo.err"; ok=0; }; \
	$(SPINEL) test/warn_widen_module_method_once.rb --emit-types -o "$$tmp/wmo.json" >/dev/null 2>&1 && test "$$(grep -o '"severity":"warning"' "$$tmp/wmo.json" | wc -l | tr -d ' ')" = 2 || { echo "infer-test: FAIL (--emit-types listed a module method's slot once for each including class)"; ok=0; }; \
	$(SPINEL) test/warn_widen_unreached_method_local.rb --warn-widen -c -o "$$tmp/wur.c" 2> "$$tmp/wur.err" >/dev/null || { echo "infer-test: FAIL (compile warn_widen_unreached_method_local)"; cat "$$tmp/wur.err"; ok=0; }; \
	if grep -q ': warning: ' "$$tmp/wur.err" || ! grep -q 'sp_int sp_sq(sp_int lv_x)' "$$tmp/wur.c"; then echo "infer-test: FAIL (a call in a method no call reaches does not widen the method it names, and --warn-widen names no slot of a method the C does not hold)"; cat "$$tmp/wur.err"; ok=0; fi; \
	$(SPINEL) test/abstract_raise_override_ret.rb -c --no-line-map -o "$$tmp/aro.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile abstract_raise_override_ret)"; ok=0; }; \
	grep -qE '^static inline SP_ALWAYS_INLINE sp_float sp_Shape_area\(sp_Shape \*self\) \{$$' "$$tmp/aro.c" && grep -qE '^static inline SP_ALWAYS_INLINE sp_float sp_area_of\(' "$$tmp/aro.c" || { echo "infer-test: FAIL (an abstract method whose body only raises made its override family's Float return nilable)"; ok=0; }; \
	$(SPINEL) test/poly_table_boxed_row_index.rb -c --no-line-map -o "$$tmp/ptb.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile poly_table_boxed_row_index)"; ok=0; }; \
	grep -A2 -E '^static .* sp_(Mem|Picked|Kept)_fetch\(sp_(Mem|Picked|Kept) \*self, sp_int lv_a\) \{$$' "$$tmp/ptb.c" | grep -c 'sp_poly_index_o\?int(' | grep -qx 3 || { echo "infer-test: FAIL (a table of Methods and Integer Arrays, an entry picked by a conditional among them too, is read as an Integer, through a local or a chained write too)"; ok=0; }; \
	$(SPINEL) test/ivar_table_module_singleton_store.rb -c --no-line-map -o "$$tmp/ims.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile ivar_table_module_singleton_store)"; ok=0; }; \
	grep -A1 -E '^static .* sp_Tab_g\(sp_Tab \*self, sp_int lv_j\) \{$$' "$$tmp/ims.c" | grep -q 'sp_poly_index_oint(' || { echo "infer-test: FAIL (a module singleton method's store into the module's own ivar counted as a store into a class's dispatch table of the same name, which then read boxed)"; ok=0; }; \
	$(SPINEL) test/recursive_return_renarrow.rb -c --no-line-map -o "$$tmp/rrn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile recursive_return_renarrow)"; ok=0; }; \
	grep -qE '^static inline sp_FloatArray \* sp_Grower_s_leaf_stats\(sp_Node \* lv_node\) \{$$' "$$tmp/rrn.c" && grep -qE '^static inline sp_FloatArray \* sp_Grower_s_leaf_pair\(' "$$tmp/rrn.c" && grep -qE '^static .*sp_float sp_Forest_draw_leaf_variance\(' "$$tmp/rrn.c" || { echo "infer-test: FAIL (a self-recursive method kept the boxed return its parameter's first, general binding gave it)"; ok=0; }; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "infer-test: pass (2 of 3)"; else exit 1; fi
infer-test-3: $(SPINEL) $(SP_RT_LIB)
	@tmp=$$(mktemp -d /tmp/spinel-infer.XXXXXX); ok=1; \
	for t in file_open_block_typed_each_user_each file_open_block_typed_each_io_buffer file_open_block_typed_each_mapped_io_buffer file_open_block_typed_each_copied_io_buffer file_open_block_typed_each_selected_io_buffer file_open_block_typed_each_filled_io_buffer file_open_block_typed_each_abstract_raise file_open_block_typed_each_native_raise file_open_block_typed_each_index_walk; do \
	$(SPINEL) test/$$t.rb -c --no-line-map -o "$$tmp/$$t.c" >/dev/null 2>&1 || { echo "infer-test: FAIL ($$t: -c)"; ok=0; }; \
	awk '/^static[^;]* sp_write_values\(.*\{$$/,/^\}/' "$$tmp/$$t.c" | grep -q 'lv_values' || { echo "infer-test: FAIL ($$t: write_values not found in the C)"; ok=0; }; \
	! awk '/^static[^;]* sp_write_values\(.*\{$$/,/^\}/' "$$tmp/$$t.c" | grep -q 'sp_proc_call(' || { echo "infer-test: FAIL ($$t: a typed Array's each in File.open's block lifted the block to a Proc because some class has a yielding each)"; ok=0; }; \
	done; \
	if [ -f "$(RBS_INC)/rbs/parser.h" ]; then \
	$(SPINEL) test/inline_rbs_nested_table_signature.rb -c --no-line-map -o "$$tmp/nts.c" 2> "$$tmp/nts.err" >/dev/null || { echo "infer-test: FAIL (compile inline_rbs_nested_table_signature)"; cat "$$tmp/nts.err"; ok=0; }; \
	! grep -q 'not applied' "$$tmp/nts.err" && grep -q '^static inline sp_float sp_total(' "$$tmp/nts.c" || { echo "infer-test: FAIL (an inline signature naming Array[Array[Float]] was dropped, its other types with it)"; cat "$$tmp/nts.err"; ok=0; }; \
	else echo "infer-test: inline_rbs_nested_table_signature skipped (no rbs parser)"; fi; \
	if [ -f "$(RBS_INC)/rbs/parser.h" ]; then \
	$(SPINEL) test/inline_rbs_table_row_moved.rb -c --no-line-map -o "$$tmp/trm.c" 2> "$$tmp/trm.err" >/dev/null || { echo "infer-test: FAIL (compile inline_rbs_table_row_moved)"; cat "$$tmp/trm.err"; ok=0; }; \
	! grep -q 'not applied' "$$tmp/trm.err" && grep -q 'sp_PtrArray \* iv_cols;' "$$tmp/trm.c" && grep -q 'sp_PtrArray \* iv_rows;' "$$tmp/trm.c" || { echo "infer-test: FAIL (a row moved within its declared table, or an insert or unshift into it, boxed the table)"; cat "$$tmp/trm.err"; ok=0; }; \
	else echo "infer-test: inline_rbs_table_row_moved skipped (no rbs parser)"; fi; \
	if [ -f "$(RBS_INC)/rbs/parser.h" ]; then \
	$(SPINEL) test/inline_rbs_class_union_join.rb -c --no-line-map -o "$$tmp/cuj.c" 2> "$$tmp/cuj.err" >/dev/null || { echo "infer-test: FAIL (compile inline_rbs_class_union_join)"; cat "$$tmp/cuj.err"; ok=0; }; \
	for cls in Holder Keeper Aliased; do \
	  awk "/^struct sp_$${cls}_s \\{/,/^\\}/" "$$tmp/cuj.c" | grep -Fq 'sp_Base * iv_model;' || { echo "infer-test: FAIL (a field declared as a union of classes under one base stayed boxed in $$cls)"; ok=0; }; \
	done; \
	grep -Fq 'sp_int sp_score(sp_Base * lv_m)' "$$tmp/cuj.c" && grep -Fq 'sp_Base * sp_pick(sp_int lv_i)' "$$tmp/cuj.c" || { echo "infer-test: FAIL (a parameter or a return declared as a union of classes under one base stayed boxed)"; ok=0; }; \
	for cls in Pair Mixed; do \
	  awk "/^struct sp_$${cls}_s \\{/,/^\\}/" "$$tmp/cuj.c" | grep -Fq 'sp_RbVal iv_x;' || { echo "infer-test: FAIL (a field declared as a union of unrelated classes or with a builtin was not boxed in $$cls)"; ok=0; }; \
	done; \
	! grep -q 'not applied' "$$tmp/cuj.err" || { echo "infer-test: FAIL (a union of classes was reported as not applied)"; cat "$$tmp/cuj.err"; ok=0; }; \
	else echo "infer-test: inline_rbs_class_union_join skipped (no rbs parser)"; fi; \
	$(SPINEL) test/nested_table_insert_unshift.rb -c --no-line-map -o "$$tmp/tiu.c" >/dev/null 2>"$$tmp/tiu.err" || { echo "infer-test: FAIL (compile nested_table_insert_unshift)"; ok=0; }; \
	! grep -q 'did not converge' "$$tmp/tiu.err" || { echo "infer-test: FAIL (a block parameter the first round narrowed as a plain local kept its pin, and the walk's boxed element unpinned it every round: the fixpoint ran to its cap)"; ok=0; }; \
	[ "$$(grep -c 'sp_PtrArray_insert_n(' "$$tmp/tiu.c")" -ge 6 ] && ! grep -q 'sp_PolyArray_insert' "$$tmp/tiu.c" || { echo "infer-test: FAIL (insert or unshift boxed a table of rows or an object array)"; ok=0; }; \
	$(SPINEL) test/warn_widen_include_in_reopening.rb --emit-types -o "$$tmp/wwi.json" >/dev/null 2>&1 && \
	  [ "$$(grep -c '"kind":"RequiredParameterNode","name":"byte"' "$$tmp/wwi.json")" = 1 ] && grep -q '"kind":"RequiredParameterNode","name":"byte","type":"int"' "$$tmp/wwi.json" || { echo "infer-test: FAIL (--emit-types gave a record of the hidden method behind an include's copy at the module method's parameter)"; ok=0; }; \
	$(SPINEL) test/warn_widen_find_ifnone_spliced.rb --warn-widen -c -o "$$tmp/wwf.c" 2> "$$tmp/wwf.err" >/dev/null || { echo "infer-test: FAIL (compile warn_widen_find_ifnone_spliced)"; cat "$$tmp/wwf.err"; ok=0; }; \
	grep -q 'warning: parameter `ifnone` of `__enum_find__0` widened' "$$tmp/wwf.err" || { echo "infer-test: FAIL (--warn-widen: a builtin a call site splices is still named once emission has run)"; cat "$$tmp/wwf.err"; ok=0; }; \
	$(SPINEL) test/warn_widen_version_entry.rb --warn-widen -c -o "$$tmp/wwv.c" 2> "$$tmp/wwv.err" >/dev/null || { echo "infer-test: FAIL (compile warn_widen_version_entry)"; cat "$$tmp/wwv.err"; ok=0; }; \
	grep -q 'warning: parameter `buffer` of `length` widened' "$$tmp/wwv.err" && ! grep -q '__cond\|a splat parameter' "$$tmp/wwv.err" || { echo "infer-test: FAIL (--warn-widen: a version entry's own parameters are not the program's)"; cat "$$tmp/wwv.err"; ok=0; }; \
	$(SPINEL) test/warn_widen_version_entry.rb --emit-types -o "$$tmp/wwv.json" >/dev/null 2>&1 && [ "$$(grep -c '"method":"length","slot":"param","param":"buffer"' "$$tmp/wwv.json")" = 1 ] && ! grep -q '__cond' "$$tmp/wwv.json" || { echo "infer-test: FAIL (--emit-types named a version entry's parameter)"; ok=0; }; \
	$(SPINEL) test/warn_widen_reopened_method_entry.rb --warn-widen -c -o "$$tmp/wwo.c" 2> "$$tmp/wwo.err" >/dev/null || { echo "infer-test: FAIL (compile warn_widen_reopened_method_entry)"; cat "$$tmp/wwo.err"; ok=0; }; \
	grep -q 'entry.rb:8:10: warning: parameter `a` of `go` widened' "$$tmp/wwo.err" && grep -q 'entry.rb:14:12: warning: parameter `a` of `go` widened' "$$tmp/wwo.err" && grep -q 'note: by construction: a method with more than one definition' "$$tmp/wwo.err" && ! grep -q '__cond\|a splat parameter' "$$tmp/wwo.err" || { echo "infer-test: FAIL (--warn-widen: a reopened method's versions are named as the program names them, and its entry is the reason)"; cat "$$tmp/wwo.err"; ok=0; }; \
	$(SPINEL) test/warn_widen_reopened_method_entry.rb --emit-types -o "$$tmp/wwo.json" >/dev/null 2>&1 && [ "$$(grep -c '"method":"go","slot":"param","param":"a"' "$$tmp/wwo.json")" = 2 ] && [ "$$(grep -c '"kind":"DefNode","name":"go"' "$$tmp/wwo.json")" = 2 ] && ! grep -q '__cond' "$$tmp/wwo.json" || { echo "infer-test: FAIL (--emit-types named a conditional def's temp)"; ok=0; }; \
	$(SPINEL) test/emit_types_cond_named_source.rb --emit-types -o "$$tmp/etc.json" >/dev/null 2>&1 && [ "$$(grep -c '"kind":"GlobalVariableWriteNode","name":"[$$]__cond_def1"' "$$tmp/etc.json")" = 1 ] && [ "$$(grep -c '"kind":"GlobalVariableReadNode","name":"[$$]__cond_def1"' "$$tmp/etc.json")" = 1 ] && [ "$$(grep -c '"name":"__condition"' "$$tmp/etc.json")" = 2 ] && [ "$$(grep -c '"name":"[$$]__cond_default"' "$$tmp/etc.json")" = 2 ] || { echo "infer-test: FAIL (--emit-types: a source name that begins with __cond has its records)"; ok=0; }; \
	$(SPINEL) test/infer/why_widen_chain.rb --warn-widen -c -o "$$tmp/wwc.c" 2> "$$tmp/wwc.err" >/dev/null || { echo "infer-test: FAIL (compile why_widen_chain)"; cat "$$tmp/wwc.err"; exit 1; }; \
	grep -q '^spinel: test/infer/why_widen_chain.rb:10:16: note: returned `v.to_s` is untyped (a candidate of the send, `Bad#to_s`, returns untyped)' "$$tmp/wwc.err" && grep -q '^spinel: test/infer/why_widen_chain.rb:7:14: note: returned `@v` is untyped' "$$tmp/wwc.err" || { echo "infer-test: FAIL (--warn-widen: why: a send on a poly receiver follows the candidate whose return degraded, not the receiver)"; cat "$$tmp/wwc.err"; ok=0; }; \
	grep -q '^spinel: test/infer/why_widen_chain.rb:15:13: note: written `\[\]` is untyped (no type of its own) (no type of its own: an empty literal); the Foo pushed into it makes an Array of objects, which has no typed form: Array\[untyped\] by representation' "$$tmp/wwc.err" || { echo "infer-test: FAIL (--warn-widen: why: an empty literal filled with objects is untyped by representation, not by the round)"; cat "$$tmp/wwc.err"; ok=0; }; \
	grep -q '^spinel: test/infer/why_widen_chain.rb:26:3: note: returned `return nil if n > 5…` is Symbol, where a `return` gives nil (two kinds meet: untyped)' "$$tmp/wwc.err" && grep -q '^spinel: test/infer/why_widen_chain.rb:26:10: note: and `nil` is nil' "$$tmp/wwc.err" || { echo "infer-test: FAIL (--warn-widen: why: a return that met two kinds names the return of the other kind)"; cat "$$tmp/wwc.err"; ok=0; }; \
	$(SPINEL) test/infer/why_widen_chain.rb -c --no-line-map -o "$$tmp/wwc2.c" 2> "$$tmp/wwc2.err" >/dev/null || { echo "infer-test: FAIL (plain compile why_widen_chain)"; cat "$$tmp/wwc2.err"; ok=0; }; \
	$(SPINEL) test/infer/why_widen_arm.rb --warn-widen --emit-types -o "$$tmp/wwa.json" 2> "$$tmp/wwa.err" >/dev/null && \
	  grep -Fq 'note: passed `item` is untyped (a parameter of the block on:)' "$$tmp/wwa.err" && \
	  grep -q '"param":"value",.*"role":"passed".*"role":"from".*"role":"passed","rbs":"Hash' "$$tmp/wwa.json" || { echo "infer-test: FAIL (a temporary arm lost the block parameter widening trace)"; ok=0; }; \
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
	awk '/^struct sp_OwnEach_s \{/,/^\}/' "$$tmp/cww.c" | grep -Fq 'sp_PtrArray * iv_output;' || { echo "infer-test: FAIL (the walk ending the block of a program's own each that drops the block's value stayed boxed)"; ok=0; }; \
	awk '/^struct sp_OwnKeep_s \{/,/^\}/' "$$tmp/cww.c" | grep -Fq 'sp_PolyArray * iv_output;' || { echo "infer-test: FAIL (the walk ending the block of a program's own each that keeps the block's value narrowed)"; ok=0; }; \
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
	! grep -q 'did not converge' "$$tmp/mhp.err" && grep -Eq 'sp_(rb_)?put\(sp_RbVal lv_hash\)' "$$tmp/mhp.c" || { echo "infer-test: FAIL (a captured method's Hash parameter that a Method call hands a boxed argument was narrowed and boxed again every round, or ended narrowed)"; ok=0; }; \
	else echo "infer-test: FAIL (compile method_capture_boxed_arg_hash_param)"; ok=0; fi; \
	$(SPINEL) test/builtin_reopen_yield_tap.rb -c --no-line-map -o "$$tmp/ryt.c" >/dev/null 2>"$$tmp/ryt.err" || { echo "infer-test: FAIL (compile builtin_reopen_yield_tap)"; ok=0; }; \
	! grep -q 'did not converge' "$$tmp/ryt.err" || { echo "infer-test: FAIL (a tap or then of a String, Symbol, Float or Range reopen typed its block parameter as the receiver and as the method's yield on alternate rounds: the fixpoint ran to its cap)"; ok=0; }; \
	$(SPINEL) test/user_tap_then_literal_block.rb -c --no-line-map -o "$$tmp/utb.c" >/dev/null 2>"$$tmp/utb.err" || { echo "infer-test: FAIL (compile user_tap_then_literal_block)"; ok=0; }; \
	! grep -q 'did not converge' "$$tmp/utb.err" || { echo "infer-test: FAIL (a user-defined tap, then or yield_self did not settle its block parameter type)"; ok=0; }; \
	SP_FIXPOINT_LOG=1 $(SPINEL) test/infer/mutator_rebind_in_proc_converges.rb -c --no-line-map -o "$$tmp/mrr.c" >/dev/null 2>"$$tmp/mrr.err" || { echo "infer-test: FAIL (compile mutator_rebind_in_proc_converges)"; ok=0; }; \
	! grep -q 'did not converge' "$$tmp/mrr.err" || { echo "infer-test: FAIL (a String mutator's receiver snapshot inside a proc was rebound to a fresh snapshot every round: the fixpoint ran to its cap)"; ok=0; }; \
	$(SPINEL) test/param_object_index_write_converges.rb -c --no-line-map -o "$$tmp/poi.c" >/dev/null 2>"$$tmp/poi.err" || { echo "infer-test: FAIL (compile param_object_index_write_converges)"; ok=0; }; \
	! grep -q 'did not converge' "$$tmp/poi.err" || { echo "infer-test: FAIL (a parameter two classes with their own []= reach was narrowed to a Hash by its String-keyed writes and met the objects again every round: the fixpoint ran to its cap)"; ok=0; }; \
	$(SPINEL) test/array_boxed_push_conditional_alias_converges.rb -c --no-line-map -o "$$tmp/bpc.c" >/dev/null 2>"$$tmp/bpc.err" || { echo "infer-test: FAIL (compile array_boxed_push_conditional_alias_converges)"; ok=0; }; \
	! grep -q 'did not converge' "$$tmp/bpc.err" || { echo "infer-test: FAIL (a boxed push into a local that is one of two other locals' Arrays pinned them again every round: the fixpoint ran to its cap)"; ok=0; }; \
	$(SPINEL) test/empty_hash_default_any_key_group_converges.rb -c --no-line-map -o "$$tmp/ehd.c" >/dev/null 2>"$$tmp/ehd.err" || { echo "infer-test: FAIL (compile empty_hash_default_any_key_group_converges)"; ok=0; }; \
	! grep -q 'did not converge' "$$tmp/ehd.err" || { echo "infer-test: FAIL (a parameter with an empty Hash default was narrowed and joined with its group's Hash of any key again every round: the fixpoint ran to its cap)"; ok=0; }; \
	for f in defined_bare_builtin_method defined_on_basic_object_subclass boxed_string_each_char_in_place instance_exec_block_params_builtin_receiver block_self_boxed_receiver_two_arms forward_dots_empty_after_leading_param; do \
	  $(SPINEL) test/$$f.rb -c --no-line-map -o "$$tmp/cvg.c" >/dev/null 2>"$$tmp/cvg.err" || { echo "infer-test: FAIL (compile $$f)"; ok=0; }; \
	  ! grep -q 'did not converge' "$$tmp/cvg.err" || { echo "infer-test: FAIL ($$f: two passes undid each other's work every round: the fixpoint ran to its cap)"; ok=0; }; \
	done; \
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
	SP_FIXPOINT_LOG=1 $(SPINEL) test/computed_ivar_set_object_array_converges.rb -c --no-line-map -o "$$tmp/cso.c" >"$$tmp/cso.log" 2>&1 || { echo "infer-test: FAIL (compile computed_ivar_set_object_array_converges)"; ok=0; }; \
	rounds=$$(sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' "$$tmp/cso.log" | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for computed_ivar_set_object_array_converges)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] && ! grep -q 'CAP' "$$tmp/cso.log" || { echo "infer-test: FAIL (a computed instance_variable_set boxed an object-array ivar and its pin narrowed it back every round: the fixpoint ran to its cap)"; ok=0; };; \
	esac; \
	rounds=$$(SP_FIXPOINT_LOG=1 $(SPINEL) test/infer/module_ivar_object_array_converges.rb -c --no-line-map -o "$$tmp/mio.c" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for module_ivar_object_array_converges)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] || { echo "infer-test: FAIL (a module's ivar write widened the includer's narrowed object array every round: the fixpoint ran to its cap)"; ok=0; };; \
	esac; \
	$(SPINEL) test/push_through_alias_types_empty.rb -c --no-line-map -o "$$tmp/pta.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (push_through_alias_types_empty did not compile)"; ok=0; }; \
	[ "$$(grep -c 'sp_PolyArray \* lv_' "$$tmp/pta.c")" = 2 ] && [ "$$(grep -c 'sp_IntArray \* lv_ek = ' "$$tmp/pta.c")" = 2 ] && grep -q 'sp_IntArray \* iv_elig;' "$$tmp/pta.c" && grep -q 'sp_StrArray \* lv_c = ' "$$tmp/pta.c" || { echo "infer-test: FAIL (push_through_alias_types_empty: a push through a local naming an empty [] left it the general Array)"; ok=0; }; \
	rounds=$$(SP_FIXPOINT_LOG=1 $(SPINEL) test/infer/const_array_new_object_table_converges.rb -c --no-line-map -o "$$tmp/cao.c" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for const_array_new_object_table_converges)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] || { echo "infer-test: FAIL (a constant written Array.new(n) { Obj.new } was widened back to the general Array every round: the fixpoint ran to its cap)"; ok=0; };; \
	esac; \
	$(SPINEL) test/push_through_param_fills_reader_ivar.rb -c --no-line-map -o "$$tmp/pfr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (push_through_param_fills_reader_ivar did not compile)"; ok=0; }; \
	grep -q 'sp_IntArray \* iv_elig;' "$$tmp/pfr.c" && grep -q 'sp_PtrArray \* iv_pts;' "$$tmp/pfr.c" || { echo "infer-test: FAIL (push_through_param_fills_reader_ivar: a reader's empty ivar a callee pushes into stayed the general Array)"; ok=0; }; \
	$(SPINEL) test/array_fill_param_beside_rest.rb -c --no-line-map -o "$$tmp/fbr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_fill_param_beside_rest did not compile)"; ok=0; }; \
	grep -q 'sp_IntArray \* lv_ys' "$$tmp/fbr.c" && grep -q 'sp_IntArray \* lv_zs' "$$tmp/fbr.c" || { echo "infer-test: FAIL (array_fill_param_beside_rest: an empty [] pushed into through a parameter ahead of a rest parameter stayed the general Array)"; ok=0; }; \
	$(SPINEL) test/array_fill_through_param_each.rb -c --no-line-map -o "$$tmp/fpe.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_fill_through_param_each did not compile)"; ok=0; }; \
	grep -q 'sp_IntArray \* lv_xs' "$$tmp/fpe.c" || { echo "infer-test: FAIL (array_fill_through_param_each: an empty [] a callee pushes into and walks with each { } stayed the general Array)"; ok=0; }; \
	$(SPINEL) test/reader_fill_each_walk.rb -c --no-line-map -o "$$tmp/rfe.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (reader_fill_each_walk did not compile)"; ok=0; }; \
	grep -q 'sp_IntArray \* iv_items;' "$$tmp/rfe.c" || { echo "infer-test: FAIL (reader_fill_each_walk: a reader's empty ivar a callee pushes into, walked with each { }, stayed the general Array)"; ok=0; }; \
	$(SPINEL) test/array_fill_answered_read_only.rb -c --no-line-map -o "$$tmp/aro.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_fill_answered_read_only did not compile)"; ok=0; }; \
	grep -q 'sp_IntArray \* lv_xs' "$$tmp/aro.c" || { echo "infer-test: FAIL (array_fill_answered_read_only: an empty [] a callee pushes into, handed back only to be summed, stayed the general Array)"; ok=0; }; \
	$(SPINEL) test/array_fill_walk_lambda_block.rb -c --no-line-map -o "$$tmp/wlb.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_fill_walk_lambda_block did not compile)"; ok=0; }; \
	grep -q 'sp_IntArray \* lv_xs' "$$tmp/wlb.c" || { echo "infer-test: FAIL (array_fill_walk_lambda_block: an empty [] a callee pushes into and walks with a lambda block stayed the general Array)"; ok=0; }; \
	$(SPINEL) test/array_fill_answer_kept_in_local.rb -c --no-line-map -o "$$tmp/akl.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_fill_answer_kept_in_local did not compile)"; ok=0; }; \
	grep -q 'sp_IntArray \* lv_ys' "$$tmp/akl.c" || { echo "infer-test: FAIL (array_fill_answer_kept_in_local: a pusher's answer kept in a local only summed stayed the general Array)"; ok=0; }; \
	rounds=$$(SP_FIXPOINT_LOG=1 $(SPINEL) test/infer/const_row_table_push_converges.rb -c --no-line-map -o "$$tmp/crp.c" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for const_row_table_push_converges)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] || { echo "infer-test: FAIL (a push into a constant table of Integer or Float rows widened it to the general Array every round: the fixpoint ran to its cap)"; ok=0; };; \
	esac; \
	$(SPINEL) test/mm_writer_hold_declined.rb -c --no-line-map -o "$$tmp/mwh.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile mm_writer_hold_declined)"; ok=0; }; \
	! grep -q 'lv___mm_v\([A-Za-z0-9_][A-Za-z0-9_]*\) = ({[^;]*lv___mm_v\1 = ' "$$tmp/mwh.c" || { echo "infer-test: FAIL (a method_missing writer's value was held again on each run of the pass, nesting the hold)"; ok=0; }; \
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
	for m in sp_step sp_acc sp_Power_mul; do grep -qE "^static [^(]*[^A-Za-z0-9_]$$m\([^)]*sp_FloatArray \* lv_u" "$$tmp/tbu.c" || { echo "infer-test: FAIL (a builtin's call on an argument no call had bound yet typed its method's return boxed, and a loop through it stayed boxed: $$m)"; ok=0; }; done; \
	rounds=$$(SP_FIXPOINT_LOG=1 $(SPINEL) test/infer/builder_param_write_converges.rb -c --no-line-map -o "$$tmp/bpw.c" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for builder_param_write_converges)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] || { echo "infer-test: FAIL (a builder block parameter's prepended write, numbered after the body, fed its reads a round late: the fixpoint ran to its cap)"; ok=0; };; \
	esac; \
	rounds=$$(SP_FIXPOINT_LOG=1 $(SPINEL) test/infer/index_op_write_temp_converges.rb -c --no-line-map -o "$$tmp/iow.c" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for index_op_write_temp_converges)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] || { echo "infer-test: FAIL (an index op-write spelled as temp writes read its temps still reset every other round: the fixpoint ran to its cap)"; ok=0; };; \
	esac; \
	rounds=$$(SP_FIXPOINT_LOG=1 $(SPINEL) test/infer/nested_paren_temp_writes_converge.rb -c --no-line-map -o "$$tmp/npt.c" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1); \
	case "$$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for nested_paren_temp_writes_converge)"; ok=0;; \
	  *) [ "$$rounds" -lt 128 ] || { echo "infer-test: FAIL (a temp nested in a temp's parenthesized value was read still reset every other round: the fixpoint ran to its cap)"; ok=0; };; \
	esac; \
	$(SPINEL) test/infer/inline_force_fanout.rb -c --no-line-map -o "$$tmp/iff.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile inline_force_fanout)"; exit 1; }; \
	grep -q 'SP_ALWAYS_INLINE [^(]* sp_f4(' "$$tmp/iff.c" && { echo "infer-test: FAIL (forced inlining copied a small-method chain past the size budget)"; ok=0; }; \
	$(SPINEL) test/infer/inline_force_send_arms.rb -c --no-line-map -o "$$tmp/ifa.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile inline_force_send_arms)"; exit 1; }; \
	grep -qE 'SP_ALWAYS_INLINE [^(]* sp_arm[0-9]+\(' "$$tmp/ifa.c" && { echo "infer-test: FAIL (forced inlining copied a method into each computed send that may reach it)"; ok=0; }; \
	grep -qE 'SP_ALWAYS_INLINE [^(]* sp_both\(' "$$tmp/ifa.c" || { echo "infer-test: FAIL (a method with a call site of its own lost the forced inline)"; ok=0; }; \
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
	! grep -qE 'sp_IntArray_set_nilable\(lv_a, |sp_IntArray_push_nilable\(lv_b, |sp_FloatArray_set_nilable\(lv_f, ' "$$tmp/anf.c" && grep -q '\] = _t[0-9]*; else sp_IntArray_set(lv_a, ' "$$tmp/anf.c" && grep -q 'sp_IntArray_push(lv_b, ' "$$tmp/anf.c" && grep -q 'sp_FloatArray_set(lv_f, ' "$$tmp/anf.c" || { echo "infer-test: FAIL (a loop storing numbers into a typed array took the nil-flag-setting store)"; ok=0; }; \
	grep -qE 'sp_IntArray_push_nilable\(lv_c, .*sp_IntArray_oget\(lv_a, ' "$$tmp/anf.c" && grep -q 'sp_IntArray_push_nilable(lv_q, sp_IntArray_pop_o(lv_b))' "$$tmp/anf.c" && grep -qE 'sp_IntArray_push\(_t[0-9]*, self->iv_v\)|sp_IntArray_push\(lv_out, self(->|\.)iv_v\)' "$$tmp/anf.c" || { echo "infer-test: FAIL (copying an element or an ivar into a typed array took the nil-flag-setting store)"; ok=0; }; \
	grep -q 'sp_IntArray_sum(sp_IntArray_nil_sum_if_flagged(lv_a, 0), 0)' "$$tmp/anf.c" && grep -q 'sp_IntArray_max_o(sp_IntArray_nil_cmp_if_flagged(lv_b))' "$$tmp/anf.c" || { echo "infer-test: FAIL (a whole-array sum or max does not ask the nil flag)"; ok=0; }; \
	grep -q 'sp_IntArray_sum(sp_IntArray_nil_sum_if_flagged(lv_m, 0), 0)' "$$tmp/anf.c" || { echo "infer-test: FAIL (the sum of an array that can hold nil does not ask its nil bitmap)"; ok=0; }; \
	$(SPINEL) test/infer/nil_narrowing_reads.rb -c --no-line-map -o "$$tmp/nnr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (nil_narrowing_reads: -c)"; ok=0; }; \
	grep -q 'if ((lv_w.v > 2LL))' "$$tmp/nnr.c" && grep -q 'if ((lv_v > lv_k))' "$$tmp/nnr.c" || { echo "infer-test: FAIL (a read a guard or an in-bounds index proves non-nil still tests for nil)"; ok=0; }; \
	grep -q '_t[0-9]*_r = lv_best.v; _t[0-9]* > _t[0-9]*_r; })' "$$tmp/nnr.c" && grep -q '_t[0-9]*_r = lv_lo.v; _t[0-9]* < _t[0-9]*_r; })' "$$tmp/nnr.c" || { echo "infer-test: FAIL (a narrowed read of a nilable local does not keep the other operand's half of the test)"; ok=0; }; \
	grep -q 'sp_int _t[0-9]* = sp_oint_val(lv_gv, ">"), _t[0-9]*_r = 0LL;' "$$tmp/nnr.c" || { echo "infer-test: FAIL (an in-bounds read of an array a write past the end can leave a nil in lost its test)"; ok=0; }; \
	$(SPINEL) test/infer/nil_narrowing_operands.rb -c --no-line-map -o "$$tmp/nno.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (nil_narrowing_operands: -c)"; ok=0; }; \
	grep -q 'lv_s = (lv_a.v > 1LL);' "$$tmp/nno.c" || { echo "infer-test: FAIL (a local an Integer operator took still tests for nil)"; ok=0; }; \
	grep -q 'sp_int _t[0-9]* = sp_oint_val(lv_b, ">"), _t[0-9]*_r = 1LL;' "$$tmp/nno.c" || { echo "infer-test: FAIL (a local after == lost its nil test)"; ok=0; }; \
	$(SPINEL) test/nil_narrowing_operands_unrelated_reopen.rb -c --no-line-map -o "$$tmp/nur.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (nil_narrowing_operands_unrelated_reopen: -c)"; ok=0; }; \
	grep -q '^ *sp_int lv_B[0-9]*_[A-Za-z0-9_]*fill_[0-9]*_k = 0;' "$$tmp/nur.c" || { echo "infer-test: FAIL (a reopened Kernel, Object, Integer or NilClass that holds no operator kept the nil test of a number an operator took)"; ok=0; }; \
	$(SPINEL) test/nil_narrowing_operands_top_level_coerce.rb -c --no-line-map -o "$$tmp/ntc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (nil_narrowing_operands_top_level_coerce: -c)"; ok=0; }; \
	grep -q '^ *sp_oint lv_B[0-9]*_[A-Za-z0-9_]*fill_[0-9]*_k = ' "$$tmp/ntc.c" || { echo "infer-test: FAIL (an operator proved a number non-nil where a top-level coerce may take the nil)"; ok=0; }; \
	$(SPINEL) test/nil_narrowing_operands_block_include.rb -c --no-line-map -o "$$tmp/nbi.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (nil_narrowing_operands_block_include: -c)"; ok=0; }; \
	grep -q '^ *sp_oint lv_B[0-9]*_[A-Za-z0-9_]*fill_[0-9]*_k = ' "$$tmp/nbi.c" || { echo "infer-test: FAIL (an operator proved a number non-nil where a module included in a block answers it for nil)"; ok=0; }; \
	$(SPINEL) test/const_early_builtin_new_names.rb -c --no-line-map -o "$$tmp/cen.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (const_early_builtin_new_names: -c)"; ok=0; }; \
	grep -q 'cst_[A-Za-z0-9_]*STRIDE' "$$tmp/cen.c" && ! grep -q 'STRIDE__set' "$$tmp/cen.c" || { echo "infer-test: FAIL (a def of a new name in a builtin made later constants test whether they are assigned)"; ok=0; }; \
	$(SPINEL) test/const_early_singleton_def_on_path.rb -c --no-line-map -o "$$tmp/ces.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (const_early_singleton_def_on_path: -c)"; ok=0; }; \
	grep -q 'cst_[A-Za-z0-9_]*CESP_K' "$$tmp/ces.c" && ! grep -q 'CESP_K__set' "$$tmp/ces.c" || { echo "infer-test: FAIL (a def on a path of the program's own classes made later constants test whether they are assigned)"; ok=0; }; \
	$(SPINEL) test/singleton_def_leaves_nested_array_typed.rb -c --no-line-map -o "$$tmp/sna.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (singleton_def_leaves_nested_array_typed: -c)"; ok=0; }; \
	awk '/^struct sp_Grid_s \{/,/^\}/' "$$tmp/sna.c" | grep -Fq 'sp_PtrArray * iv_rows;' || { echo "infer-test: FAIL (a def on the class Array boxed the rows of a nested array)"; ok=0; }; \
	$(SPINEL) test/gc_root_hoisted_arg_once.rb -c --no-line-map -o "$$tmp/rha.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (gc_root_hoisted_arg_once: -c)"; ok=0; }; \
	awk '/ sp_make_tree\(sp_int lv_depth\) \{/,/^}/' "$$tmp/rha.c" > "$$tmp/rha_mt.c"; \
	grep -q 'sp_make_tree(' "$$tmp/rha_mt.c" && ! grep -Eq '_gcf\.v\[[0-9]+\] = _gcf\.v\[[0-9]+\];|_t[0-9]+ = _t[0-9]+;' "$$tmp/rha_mt.c" || { echo "infer-test: FAIL (an argument the call hoisted into a rooted temp is copied into a second rooted one)"; ok=0; }; \
	$(SPINEL) test/builtin_new_call_before_prepend.rb -c --no-line-map --no-root-frame -o "$$tmp/preres.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (builtin_new_call_before_prepend: -c)"; ok=0; }; \
	grep -q 'sp_poly_replace_any(' "$$tmp/preres.c" && ! grep -Eq 'sp_PolyArray \* *_t[0-9]+ = _t[0-9]+; SP_GC_ROOT\(' "$$tmp/preres.c" || { echo "infer-test: FAIL (nil dispatch copied an already rooted Array.new result)"; ok=0; }; \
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
	  $(SPINEL) packages/ffi/test/ffi_pointer_address_word.rb -c --no-line-map -o "$$tmp/paw.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ffi_pointer_address_word: -c)"; ok=0; }; \
	  awk '/^struct sp_AbstractMemory_s \{/,/^\}/' "$$tmp/paw.c" | grep -Fq 'sp_int iv_address;' || { echo "infer-test: FAIL (ffi_pointer_address_word: an FFI pointer's address became a box)"; ok=0; }; \
	  if [ -f "$(RBS_INC)/rbs/parser.h" ]; then \
	  grep -qE '^static inline SP_ALWAYS_INLINE sp_int sp_Addr_s_at\(sp_Pointer \* lv_ptr, sp_int lv_off\);$$' "$$tmp/paw.c" || { echo "infer-test: FAIL (ffi_pointer_address_word: an FFI pointer's address became a box, so a method declared to answer an Integer from it answers one)"; ok=0; }; \
	  else echo "infer-test: ffi_pointer_address_word signature skipped (no rbs parser)"; fi; \
	fi; \
	$(SPINEL) test/object_array_sort_by.rb -c --no-line-map -o "$$tmp/oas.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile object_array_sort_by)"; ok=0; }; \
	awk '/^struct sp_Store_s \{/,/^\}/' "$$tmp/oas.c" | grep -Fq 'sp_PtrArray * iv_items;' || { echo "infer-test: FAIL (a sort_by or a sort with a comparator kept an Array of one class boxed)"; ok=0; }; \
	$(SPINEL) test/bignum_bit_length_direct.rb -c --no-line-map -o "$$tmp/bbl.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (bignum_bit_length_direct: -c)"; ok=0; }; \
	grep -q 'sp_bigint_bit_length(' "$$tmp/bbl.c" && ! grep -q '__int_bit_length__[0-9]*(sp_Bigint \*' "$$tmp/bbl.c" || { echo "infer-test: FAIL (bit_length of a Bignum shifts the receiver in builtins/integer.rb's loop)"; ok=0; }; \
	$(SPINEL) test/infer/ie_class_value_mixed_forward_order.rb --emit-types -o "$$tmp/iemf.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (ie_class_value_mixed_forward_order: --emit-types)"; ok=0; }; \
	grep -q '"line":16,.*"kind":"SelfNode","type":"class","rbs":"Module"' "$$tmp/iemf.json" && grep -q '"line":31,.*"kind":"SelfNode","type":"class","rbs":"Module"' "$$tmp/iemf.json" || { echo "infer-test: FAIL (ie_class_value_target stopped before class-forward candidate after conflicting object targets)"; ok=0; }; \
	for t in object_array_seed_alias_ewi object_array_seed_alias_each; do \
	  $(SPINEL) test/$$t.rb -c --no-line-map -o "$$tmp/oasa.c" >/dev/null 2>&1 || { echo "infer-test: FAIL ($$t: -c)"; ok=0; continue; }; \
	  grep -qE '^static [^(]*sp_FloatArray \* sp_Member_fit\(' "$$tmp/oasa.c" || { echo "infer-test: FAIL ($$t: an Array of objects from Array.new(0) { C.new } grouped with a Float Array its block reads boxed that Float Array)"; ok=0; }; \
	done; \
	$(SPINEL) test/float_table_row_alias_opassign.rb -c --no-line-map -o "$$tmp/ftra.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (float_table_row_alias_opassign: -c)"; ok=0; }; \
	grep -qE '^static [^(]*sp_PtrArray \* sp_build\(' "$$tmp/ftra.c" && grep -qE '^static [^(]*sp_float sp_total\(sp_PtrArray \*' "$$tmp/ftra.c" || { echo "infer-test: FAIL (float_table_row_alias_opassign: row = t[i] beside an op-assign through each's row grouped the table with its rows and boxed both)"; ok=0; }; \
	$(SPINEL) test/int_table_row_alias_opassign.rb -c --no-line-map -o "$$tmp/itra.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (int_table_row_alias_opassign: -c)"; ok=0; }; \
	grep -qE '^static [^(]*sp_int sp_widths\(sp_PtrArray \*' "$$tmp/itra.c" || { echo "infer-test: FAIL (int_table_row_alias_opassign: a top-level table read as the general Array decided the table's site kind and boxed it with its rows)"; ok=0; }; \
	$(SPINEL) --dump-repr test/infer/symbol_may_nil.rb > "$$tmp/smn.repr" 2>/dev/null || { echo "infer-test: FAIL (symbol_may_nil: --dump-repr)"; ok=0; }; \
	grep -Fqx 'ivar SymBox @s: scalar ty=symbol may_nil' "$$tmp/smn.repr" && \
	grep -Fqx 'ivar SymBox @t: scalar ty=symbol' "$$tmp/smn.repr" && \
	grep -Fqx 'local sym_maybe_nil s: scalar ty=symbol may_nil' "$$tmp/smn.repr" && \
	grep -Fqx 'local sym_maybe_nil x: scalar ty=symbol may_nil' "$$tmp/smn.repr" && \
	grep -Fqx 'local sym_maybe_nil_calls s: scalar ty=symbol may_nil' "$$tmp/smn.repr" && \
	grep -Fqx 'local sym_maybe_nil_calls y: scalar ty=symbol may_nil' "$$tmp/smn.repr" && \
	grep -Fqx 'local sym_maybe_nil_calls z: scalar ty=symbol may_nil' "$$tmp/smn.repr" && \
	grep -Fqx 'local sym_never_nil s: scalar ty=symbol' "$$tmp/smn.repr" && \
	grep -Fqx 'local sym_never_nil x: scalar ty=symbol' "$$tmp/smn.repr" && \
	grep -Fqx 'local sym_never_nil y: scalar ty=symbol' "$$tmp/smn.repr" || { echo "infer-test: FAIL (symbol_may_nil: Repr.may_nil missed nilable Symbol or over-marked definite Symbol)"; ok=0; }; \
	$(SPINEL) test/oa_elem_call_on_narrowed_slot.rb -c --no-line-map -o "$$tmp/oec.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile oa_elem_call_on_narrowed_slot)"; ok=0; }; \
	[ "$$(grep -c 'sp_PtrArray \* lv_bt = ' "$$tmp/oec.c")" = 4 ] && grep -q 'sp_Store_sum(sp_Store \*self, sp_IOBuffer \* lv_buf' "$$tmp/oec.c" || { echo "infer-test: FAIL (oa_elem_call_on_narrowed_slot: an Array of what a method answers on an element of a one-class Array stayed boxed)"; ok=0; }; \
	$(SPINEL) test/oa_elem_call_beside_open_box.rb -c --no-line-map -o "$$tmp/oeb.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile oa_elem_call_beside_open_box)"; ok=0; }; \
	grep -q 'sp_PolyArray \* lv_bt = ' "$$tmp/oeb.c" || { echo "infer-test: FAIL (oa_elem_call_beside_open_box: a call's class narrowed an Array beside a box its facts leave open)"; ok=0; }; \
	$(SPINEL) test/infer/complex_check_float_sqrt.rb -c --no-line-map -o "$$tmp/ccf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile complex_check_float_sqrt)"; ok=0; }; \
	! grep -qE 'sp_poly_math_sqrt\(|sp_poly_fdiv_v\(' "$$tmp/ccf.c" && [ "$$(grep -c 'sp_float_opt_to_s(' "$$tmp/ccf.c")" -ge 2 ] || { echo "infer-test: FAIL (complex_check_float_sqrt: Integer exponents, a modular pow or Integer#fdiv's is_a?(Complex) arm counted as making a Complex, so a boxed Math.sqrt or fdiv stayed boxed)"; ok=0; }; \
	$(SPINEL) test/infer/complex_check_pow_spread.rb -c --no-line-map -o "$$tmp/ccp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (compile complex_check_pow_spread)"; ok=0; }; \
	grep -q 'sp_poly_math_sqrt(' "$$tmp/ccp.c" || { echo "infer-test: FAIL (complex_check_pow_spread: pow(0.5, *spread) read as a modular pow made no Complex, so a boxed Math.sqrt answered a Float)"; ok=0; }; \
	for f in packages/openssl/test/ffi_offload_with_openssl_*.rb; do \
	  $(SPINEL) "$$f" -c --no-line-map -o "$$tmp/oso.c" >/dev/null 2>&1 || { echo "infer-test: FAIL ($$f: -c)"; ok=0; continue; }; \
	  want=0; case "$$f" in *_set_params.rb) want=1;; esac; \
	  got=0; grep -qE 'sp_ssl_set_(alpn|sni|verify)_dispatcher\(&' "$$tmp/oso.c" && got=1; \
	  [ $$got = $$want ] || { echo "infer-test: FAIL ($$f: a call registering an OpenSSL callback is written: $$got, want $$want. The callback is package_only, so a setter reached by mistake no longer refuses the test's offload: true)"; ok=0; }; \
	done; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "infer-test: pass (3 of 3)"; else exit 1; fi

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
	+@$(MAKE) --no-print-directory alloc-report-test infer-test collect-errors-test spin-check diff-test run-test traits-check-test ty-setter-check node-fields-check route-audit entry-names-check imemo-shadow-test bop-arity-check-test bop-features-check-test bop-callbacks-test bop-share-check-test poly-cold-test share-strings-test wrap-test process-clock-test process-fork-fail-test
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
