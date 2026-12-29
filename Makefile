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
SP_HASH := \#
sp_mk_sh_val = $(subst ','\'',$(subst $(SP_HASH),\$(SP_HASH),$(subst $$,$$$$,$(1))))
sp_prepend_path = $(if $(findstring :$(1):,:$(2):),$(2),$(1)$(if $(2),:$(2)))
SP_OSSL_PROBE_LIBS := $(if $(IS_WINDOWS),,$(if $(filter Linux,$(HOST_UNAME)),-ldl -lpthread))
SP_ORIG_ENV_SH = $(if $(SP_ORIG_CPATH),CPATH='$(subst ','\'',$(SP_ORIG_CPATH))'; export CPATH,unset CPATH); $(if $(SP_ORIG_LIBRARY_PATH),LIBRARY_PATH='$(subst ','\'',$(SP_ORIG_LIBRARY_PATH))'; export LIBRARY_PATH,unset LIBRARY_PATH);
SP_OSSL_PROBE = $(shell $(SP_ORIG_ENV_SH) d=$$(mktemp -d) && printf '\043include <openssl/ssl.h>\nint main(void){return TLS_client_method()!=0;}\n' > $$d/p.c 2>/dev/null && $(CC) $(1) $$d/p.c -lssl -lcrypto $(SP_OSSL_PROBE_LIBS) -o $$d/p >/dev/null 2>&1 && $(CC) $(1) $(SEC_FLAGS) -fsyntax-only -Ilib -Ipackages/openssl packages/openssl/sp_openssl.c >/dev/null 2>&1 && echo yes; rm -rf $$d)
HOMEBREW_PREFIXES := /opt/homebrew /usr/local
SP_PROBE_CACHE ?= build/.probe.mk

ifeq (,$(SP_SKIP_PROBES))
# Cache system library and compiler-flag probes in $(SP_PROBE_CACHE) keyed on
# toolchain + target + caller search paths so repeated builds and sub-makes
# skip redundant compile/link/brew/pkg-config probes. `make clean` removes it.
ifeq ($(origin SP_ORIG_CPATH),undefined)
  export SP_ORIG_CPATH := $(CPATH)
endif
ifeq ($(origin SP_ORIG_LIBRARY_PATH),undefined)
  export SP_ORIG_LIBRARY_PATH := $(LIBRARY_PATH)
endif
SP_PROBE_VARS := OPENSSL_AVAILABLE OPENSSL_PREFIX OPENSSL_CPPFLAGS OPENSSL_LDFLAGS LIBFFI_CPPFLAGS LIBFFI_LIBDIR FFI_AVAILABLE SQLITE3_CFLAGS SQLITE3_LIBS SQLITE3_AVAILABLE RT_NO_SPEC_CALLS
SP_PROBE_OVERRIDDEN := $(filter-out undefined file,$(foreach v,$(SP_PROBE_VARS),$(origin $(v))))
SP_USE_PROBE_CACHE := $(if $(SP_PROBE_CACHE),$(if $(filter openssl-prefix-show,$(MAKECMDGOALS)),,$(if $(SP_PROBE_OVERRIDDEN),,1)))
SP_PROBE_SRC_FILES := $(sort $(filter-out lib/spinel_rt_responds_generated.h,$(wildcard lib/*.h lib/spinel/*.h packages/openssl/*.[ch] packages/ffi/*.[ch])) $(PLATFORM_HDRS))
SP_PROBE_KEY := $(if $(SP_USE_PROBE_CACHE),$(shell { printf '%s\n' '$(subst ','\'',$(CC)|$(SEC_FLAGS)|$(PLATFORM_FLAGS)|$(SPINEL_INT_BITS)|$(HOST_UNAME)|$(SP_ORIG_CPATH)|$(SP_ORIG_LIBRARY_PATH)|$(C_INCLUDE_PATH)|$(SDKROOT)|$(HOMEBREW_PREFIXES)|$(HOMEBREW_PREFIX)|$(PKG_CONFIG_PATH)|$(PKG_CONFIG_LIBDIR)|$(PATH))'; cat $(SP_PROBE_SRC_FILES) 2>/dev/null; } | cksum | awk '{print $$1 "-" $$2}'))
SP_USE_PROBE_CACHE := $(if $(SP_PROBE_KEY),$(SP_USE_PROBE_CACHE))
ifneq ($(SP_USE_PROBE_CACHE),)
  -include $(SP_PROBE_CACHE)
endif
ifneq ($(if $(SP_USE_PROBE_CACHE),$(strip $(SP_CACHED_PROBE_KEY)),__no_cache__),$(if $(SP_USE_PROBE_CACHE),$(SP_PROBE_KEY),__force__))
  OPENSSL_PREFIX :=
  OPENSSL_CPPFLAGS :=
  OPENSSL_LDFLAGS :=
  OPENSSL_AVAILABLE := $(call SP_OSSL_PROBE,)
  ifneq ($(OPENSSL_AVAILABLE),yes)
    # `brew --prefix` first: it knows a non-default HOMEBREW_PREFIX, which the
    # default pair below does not. The pair is the fallback for a host with
    # the install but without brew on PATH (a CI image that untars it, say).
    # There too openssl@3 comes first, then the unversioned keg, then the last
    # versioned one: a host can have openssl@4 and no openssl@3.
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
    endif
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
  # The package lays out pointers and `long` as 64-bit: not on a 32-bit target.
  ifeq ($(SPINEL_INT_BITS),32)
    FFI_AVAILABLE := no
  else
    # The probe's scratch is under build/, not mktemp's: a sandboxed build whose
    # temporary directory is not writable answered "no" here, and left sp_ffi.o
    # unbuilt with no word of it (#12868). PID-unique directory avoids races under
    # parallel sub-makes. PLATFORM_FLAGS: on Windows, the shim headers (lib/win32).
    FFI_AVAILABLE := $(shell $(SP_ORIG_ENV_SH) d=build/.ffi-probe.$$$$ && mkdir -p $$d && printf 'int main(void){return 0;}\n' > $$d/p.c 2>/dev/null && $(CC) $$d/p.c $(if $(LIBFFI_LIBDIR),-L$(LIBFFI_LIBDIR)) -lffi -o $$d/p >/dev/null 2>&1 && $(CC) $(LIBFFI_CPPFLAGS) $(PLATFORM_FLAGS) -fsyntax-only -Ilib -Ipackages/ffi packages/ffi/sp_ffi.c >/dev/null 2>&1 && echo yes; rm -rf $$d)
  endif
  SQLITE3_CFLAGS := $(shell pkg-config --cflags sqlite3 2>/dev/null)
  SQLITE3_LIBS := $(shell pkg-config --libs sqlite3 2>/dev/null || echo -lsqlite3)
  SQLITE3_AVAILABLE := $(shell $(SP_ORIG_ENV_SH) d=$$(mktemp -d) && printf '\043include <sqlite3.h>\nint main(void){return sqlite3_libversion_number()==0;}\n' > $$d/p.c 2>/dev/null && $(CC) $(SQLITE3_CFLAGS) $$d/p.c $(SQLITE3_LIBS) -o $$d/p >/dev/null 2>&1 && echo yes; rm -rf $$d)
  # GCC 16 at -O2 turns a call through a function pointer loaded from a structure
  # into a direct reference to the function it guesses is stored there. The
  # reference holds the function's section in the link: through a Hash's default
  # proc, the startup hook sp_json_symbolize kept boxed equality and its Bignum
  # arm in a program that uses neither (test/small-target/no_bigint_boxed.rb:
  # 652 KB of text with --no-bigint, 353 without the references).
  # Empty for a compiler that does not take the option.
  RT_NO_SPEC_CALLS := $(shell $(CC) -Werror -fno-speculatively-call-stored-functions -x c -c /dev/null -o /dev/null >/dev/null 2>&1 && echo -fno-speculatively-call-stored-functions)
  ifneq ($(SP_USE_PROBE_CACHE),)
    SP_PROBE_SAVED := $(shell ( mkdir -p '$(subst ','\'',$(dir $(SP_PROBE_CACHE)))' && t='$(subst ','\'',$(SP_PROBE_CACHE)).tmp.'$$$$ && { \
      printf 'SP_CACHED_PROBE_KEY := %s\n' '$(SP_PROBE_KEY)'; \
      printf 'OPENSSL_AVAILABLE := %s\n' '$(call sp_mk_sh_val,$(OPENSSL_AVAILABLE))'; \
      printf 'OPENSSL_PREFIX := %s\n' '$(call sp_mk_sh_val,$(OPENSSL_PREFIX))'; \
      printf 'OPENSSL_CPPFLAGS := %s\n' '$(call sp_mk_sh_val,$(OPENSSL_CPPFLAGS))'; \
      printf 'OPENSSL_LDFLAGS := %s\n' '$(call sp_mk_sh_val,$(OPENSSL_LDFLAGS))'; \
      printf 'LIBFFI_CPPFLAGS := %s\n' '$(call sp_mk_sh_val,$(LIBFFI_CPPFLAGS))'; \
      printf 'LIBFFI_LIBDIR := %s\n' '$(call sp_mk_sh_val,$(LIBFFI_LIBDIR))'; \
      printf 'FFI_AVAILABLE := %s\n' '$(call sp_mk_sh_val,$(FFI_AVAILABLE))'; \
      printf 'SQLITE3_CFLAGS := %s\n' '$(call sp_mk_sh_val,$(SQLITE3_CFLAGS))'; \
      printf 'SQLITE3_LIBS := %s\n' '$(call sp_mk_sh_val,$(SQLITE3_LIBS))'; \
      printf 'SQLITE3_AVAILABLE := %s\n' '$(call sp_mk_sh_val,$(SQLITE3_AVAILABLE))'; \
      printf 'RT_NO_SPEC_CALLS := %s\n' '$(call sp_mk_sh_val,$(RT_NO_SPEC_CALLS))'; \
    } > "$$t" && mv "$$t" '$(subst ','\'',$(SP_PROBE_CACHE))' || rm -f "$$t" ) 2>/dev/null)
  endif
endif
ifeq ($(OPENSSL_AVAILABLE),yes)
  ifneq ($(OPENSSL_PREFIX),)
    # The compiler shells out to cc for a program's final link, and the -lssl
    # that openssl.rb's ffi_lib puts on that line needs the -L too. Exported
    # rather than threaded through each recipe because the link happens inside
    # `bin/spinel`, one process further down. Set ONLY on a host that needed a
    # prefix, so a default host's environment is untouched.
    export CPATH := $(call sp_prepend_path,$(OPENSSL_PREFIX)/include,$(CPATH))
    export LIBRARY_PATH := $(call sp_prepend_path,$(OPENSSL_PREFIX)/lib,$(LIBRARY_PATH))
    # LIBRARY_PATH is the LINKER's search path; it says nothing to the loader.
    # On macOS that is enough -- a Homebrew dylib's install name is absolute
    # (`otool -D` on libssl.dylib prints the keg path), so a linked binary
    # already knows where to find it at run time. An ELF host is the other way
    # round: the -L leaves no RUNPATH behind, so a package test would link and
    # then die at exec with `libssl.so.3: cannot open shared object file`. Same
    # reason as the two above for being an export rather than a flag -- the run
    # is a child process of the test recipe.
    export LD_LIBRARY_PATH := $(call sp_prepend_path,$(OPENSSL_PREFIX)/lib,$(LD_LIBRARY_PATH))
    # The exports above live only as long as `make`: a `spinel` run afterwards
    # (or `spin build`) linked `-lssl` with no -L and failed with `library
    # 'ssl' not found` (#7191). The probed directory is recorded in the
    # compiler (spinel_rev.h), which puts it beside the package's -l flags.
    export SPINEL_OPENSSL_LIBDIR := $(OPENSSL_PREFIX)/lib
  endif
endif
# A libffi outside the default search path: the -lffi that ffi.rb's ffi_lib
# puts on a program's link line, and the loader at run time, need the
# directory too -- exported for the same reasons as OPENSSL_PREFIX's above.
ifneq ($(LIBFFI_LIBDIR),)
  export LIBRARY_PATH := $(call sp_prepend_path,$(LIBFFI_LIBDIR),$(LIBRARY_PATH))
  export LD_LIBRARY_PATH := $(call sp_prepend_path,$(LIBFFI_LIBDIR),$(LD_LIBRARY_PATH))
endif
endif
BUNDLED_NATIVE_OBJS = packages/json/sp_json.o packages/stringio/sp_stringio.o packages/strscan/sp_strscan.o packages/base64/sp_base64.o packages/tmpdir/sp_tmpdir.o packages/etc/sp_etc.o packages/syslog/sp_syslog.o packages/fcntl/sp_fcntl.o packages/rbconfig/sp_rbconfig.o packages/zlib/sp_zlib.o packages/pty/sp_pty.o
ifeq ($(OPENSSL_AVAILABLE),yes)
# (the libcrypto half and the libssl half, which a program links only when it
# calls into it: see native_module_on_call in src/codegen.c)
BUNDLED_NATIVE_OBJS += packages/openssl/sp_openssl.o packages/openssl/sp_openssl_ssl.o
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

# Download a pre-built gem from rubygems.org and extract its bundled C sources
# (the .gem ships the generated headers -- no rake/bundler needed).
# $(1)=gem name, $(2)=version, $(3)=sentinel header path
define FETCH_GEM
$(3):
	@mkdir -p vendor/$(1)
	@echo 'Fetching $(1) v$(2) from $$(GEMS_URL_SHOWN)...'
	@tmpdir=$$$$(mktemp -d); \
	 if curl -fsSL -o $$$$tmpdir/$(1)-$(2).gem '$$(GEMS_URL_SH)/gems/$(1)-$(2).gem' && \
	    tar -xf $$$$tmpdir/$(1)-$(2).gem -C $$$$tmpdir data.tar.gz && \
	    tar -xzf $$$$tmpdir/data.tar.gz -C vendor/$(1); then rm -rf $$$$tmpdir; \
	 else rm -rf $$$$tmpdir; rm -f $$@; \
	   echo 'Error: could not fetch or unpack $$(GEMS_URL_SHOWN)/gems/$(1)-$(2).gem.'; \
	   echo "  Set GEMS_URL to a rubygems.org mirror, or put the gem's C sources"; \
	   echo "  (include/ and src/ of $(1) v$(2)) in vendor/$(1)."; \
	   exit 1; fi
	@test -f $$@ && echo "$(1) v$(2) ready at vendor/$(1)"
endef
$(eval $(call FETCH_GEM,prism,$(PRISM_VERSION),vendor/prism/include/prism/diagnostic.h))
$(eval $(call FETCH_GEM,rbs,$(RBS_VERSION),vendor/rbs/include/rbs/parser.h))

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
ifneq ($(or $(if $(SP_SKIP_PROBES),,1),$(filter value-edges-% node-kinds-% implied-calls-%,$(MAKECMDGOALS))),)
ifeq ($(origin PRISM_DIR),undefined)
  PRISM_DIR := $(shell ruby -rprism -e 'puts $$LOADED_FEATURES.grep(/prism/).first.sub(%r{/lib/.*}, "")' 2>/dev/null)
endif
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
# Replace $@ from $$t only when content changed, avoiding spurious rebuilds.
UPDATE_IF_CHANGED = if cmp -s $$t $@; then rm -f $$t; else mv $$t $@; fi

# ---- Prism static library ----

build/prism/.flags: FORCE
	@mkdir -p build/prism
	@t=$@.tmp.$$$$; \
	printf '%s\n%s\n' '$(PRISM_FLAGS)' '$(PRISM_OBJ)' > $$t; \
	$(UPDATE_IF_CHANGED)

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

SPINEL_HDRS = src/cext_bridge.h src/builtin_ops.h src/implicit_calls.h src/codegen_call_arms.h src/builtin_names.h lib/sp_builtin_classes.h lib/sp_errno_names.h lib/sp_kernel_private.h lib/sp_sym_names.h src/call_plan.h src/value_pos.h src/value_origin.h src/implied_calls.h src/node_kinds.inc src/well_known_syms.inc src/codegen_poly.h src/repr.h src/holder.h src/node_table.h src/codegen.h src/codegen_internal.h src/types.h src/compiler.h src/analyze.h src/analyze_internal.h src/analyze_nullable.h src/analyze_body_desugar.h src/analyze_method_obj.h src/ffi_spec.h src/csplit.h src/ct_value.h src/ct_eval.h src/sp_buf.h src/sp_xalloc.h src/sp_strtab.h src/sp_strlist.h $(PLATFORM_HDRS)
# These tables are included by a single translation unit in each build.
SPINEL_OBJ_DIRS := build/csrc build/csrc-work build/csrc-trace build/csrc-san
$(addsuffix /builtin_names.o,$(SPINEL_OBJ_DIRS)): src/builtin_arity.inc src/builtin_method_tables.inc src/core_class_methods.inc src/core_singleton_methods.inc src/package_facts.inc $(wildcard src/*_method_names.inc)
$(addsuffix /builtin_ops.o,$(SPINEL_OBJ_DIRS)) build/csrc/builtin_ops-share-check.o: src/builtin_callbacks.inc src/builtin_name_traits.inc src/builtin_share_pure.inc src/builtin_zero_ops.inc
$(addsuffix /implied_calls.o,$(SPINEL_OBJ_DIRS)): src/implied_calls.inc
$(addsuffix /types.o,$(SPINEL_OBJ_DIRS)): src/ty_traits.inc
$(addsuffix /value_pos.o,$(SPINEL_OBJ_DIRS)): src/value_pos_arms.inc src/value_pos_edges.inc

SPINEL_OBJ  = build/csrc/node_table.o build/csrc/types.o build/csrc/sp_buf.o build/csrc/sp_xalloc.o build/csrc/compiler.o \
               build/csrc/analyze_narrow_int.o \
               build/csrc/ffi_spec.o build/csrc/ct_value.o build/csrc/ct_eval.o build/csrc/analyze_ct.o build/csrc/analyze_supermaker.o build/csrc/analyze_unused_block.o \
               build/csrc/analyze_narrow.o \
               build/csrc/analyze.o build/csrc/analyze_nullable.o build/csrc/analyze_body_desugar.o build/csrc/analyze_method_obj.o build/csrc/analyze_obj_array.o build/csrc/analyze_util.o build/csrc/analyze_infer.o build/csrc/analyze_infer_recv.o build/csrc/analyze_desugar_sce.o build/csrc/analyze_capture.o build/csrc/analyze_ie.o \
               build/csrc/analyze_desugar_masgn.o build/csrc/analyze_core_extend.o \
               build/csrc/analyze_cext.o build/csrc/analyze_scope.o build/csrc/analyze_pass.o build/csrc/analyze_desugar.o build/csrc/analyze_nil.o build/csrc/analyze_presence.o build/csrc/refine.o build/csrc/analyze_raise.o build/csrc/analyze_cls.o build/csrc/analyze_arm.o build/csrc/analyze_const.o build/csrc/analyze_program.o build/csrc/analyze_elab.o build/csrc/analyze_lower.o build/csrc/analyze_rbs.o build/csrc/repr.o build/csrc/holder.o build/csrc/codegen.o build/csrc/codegen_util.o build/csrc/ty_traits_check.o \
               build/csrc/analyze_unset.o \
               build/csrc/codegen_fold.o build/csrc/codegen_call.o build/csrc/codegen_call_ctor.o build/csrc/codegen_call_lazy.o build/csrc/codegen_call_nil.o build/csrc/codegen_call_poly.o build/csrc/codegen_call_method.o build/csrc/codegen_call_bind.o build/csrc/codegen_call_io.o build/csrc/codegen_call_kernel.o build/csrc/codegen_call_exception.o build/csrc/codegen_call_module.o build/csrc/codegen_call_string.o build/csrc/codegen_call_class.o build/csrc/codegen_dsend.o build/csrc/codegen_call_operator.o build/csrc/codegen_call_object.o build/csrc/codegen_ops.o build/csrc/codegen_call_concurrency.o build/csrc/codegen_call_numeric.o build/csrc/codegen_call_hash.o build/csrc/codegen_call_array.o build/csrc/codegen_view.o build/csrc/builtin_ops.o build/csrc/builtin_names.o build/csrc/codegen_call_recv.o build/csrc/codegen_iter.o build/csrc/call_plan.o build/csrc/value_pos.o build/csrc/value_origin.o build/csrc/implied_calls.o build/csrc/implicit_calls.o build/csrc/codegen_poly_plan.o build/csrc/codegen_str.o \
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
# Load-record verification/dump, constant keys, and method_defined?/super queries.
SPINEL_HDRS += src/analyze_elab_internal.h
SPINEL_OBJ  += build/csrc/analyze_elab_check.o build/csrc/analyze_elab_const.o build/csrc/analyze_elab_md.o
# Compile-time engine, platform, constant-pick, and visibility-section branch folding.
SPINEL_OBJ  += build/csrc/analyze_desugar_engine.o
# Index-assignment, attribute/constant/reopened op-write, rescue `===`, and
# class-body `unless method_defined?` guard desugaring.
SPINEL_OBJ  += build/csrc/analyze_desugar_op_write.o build/csrc/analyze_desugar_rescue_eqq.o build/csrc/analyze_desugar_md_guard.o
# Constant lookup, value-path constant write, and dynamic const_get / const_defined? desugaring.
SPINEL_OBJ  += build/csrc/analyze_desugar_const.o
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
# share-check builds still use the shared header list.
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
	$(UPDATE_IF_CHANGED)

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
	$(UPDATE_IF_CHANGED)

build/csrc/codegen_util.o: build/csrc/sp_rt_names.h

FORCE:

export SP_RBS_CFG = $(INLINE_RBS_CFLAGS)
build/csrc/.rbs-cfg: FORCE | build/csrc
	@t=$@.tmp.$$$$; \
	printf '%s\n' "$$SP_RBS_CFG" > $$t; \
	$(UPDATE_IF_CHANGED)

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
RE_MT_OBJ = $(patsubst lib/regexp/%.c,build/mt/regexp/%.o,$(RE_SRC))

$(SPINEL_NO_RBS): $(SPINEL_OBJ) $(SP_PARSE_NO_RBS_OBJ) build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(PLATFORM_OBJ)
	$(CC) $(CFLAGS) $(SPINEL_OBJ) $(SP_PARSE_NO_RBS_OBJ) build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(PLATFORM_OBJ) $(PLATFORM_LIBS) -lm $(LDFLAGS) $(SPINEL_LDFLAGS) -o $@

# ---- Profile-guided build of the compiler (make pgo) ----
#
# Only bin/spinel changes: the runtime libraries and the programs Spinel
# compiles are not built here. The compiler's objects are rebuilt twice, so
# `make pgo` starts from a clean compiler tree and takes about three builds'
# worth of time. PGO_CC=... names the compiler if CC is not a plain gcc/clang.
PGO_DIR  = $(CURDIR)/build/pgo
PGO_IS_CLANG := $(if $(filter 1,$(CC_IS_CLANG)),clang,)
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

# backtrace(3) is libexecinfo's on the BSDs (not for a Windows target, common.mk's test), for a link
# of the runtime archive outside bin/spinel (add_host_libs adds it there)
PLATFORM_LIBS += $(if $(IS_WINDOWS),,$(if $(filter FreeBSD NetBSD OpenBSD,$(HOST_UNAME)),-lexecinfo))
# dladdr is libdl's before glibc 2.34
SPINEL_TRACE_LIBS = $(if $(filter Linux,$(HOST_UNAME)),-ldl)
# dlopen for the ext tests' hosts: libdl, which OpenBSD and NetBSD have none of (libc's)
DL_LIBS = $(if $(filter OpenBSD NetBSD,$(HOST_UNAME)),,-ldl)
# a line's trailing CR dropped: sed's \r is a GNU extension (OpenBSD's reads
# it as r), so the CR comes from printf
STRIP_CR = LC_ALL=C sed "s/$$(printf "\r")\$$//"

# Generate compile + header-dep + link rules for an instrumented compiler
# variant (`build/spinel-work`, `build/spinel-trace`, `build/spinel-san`):
# $(1)=binary, $(2)=objdir, $(3)=cflags, $(4)=extra_objs, $(5)=parse_objs,
# $(6)=extra_ldflags (before objects), $(7)=extra_libs (after objects)
SPINEL_VARIANT_OBJS :=
define SPINEL_VARIANT_RULES
SPINEL_VARIANT_OBJS += $$(patsubst build/csrc/%.o,$(2)/%.o,$$(SPINEL_OBJ)) $(4)
$(2)/%.o: src/%.c | build/csrc
	@mkdir -p $(2)
	$$(CC) $$(CFLAGS) $$(SPINEL_DEPFLAGS) $(3) -Isrc -Ibuild/csrc -I$$(PRISM_INC) -c $$< -o $$@
$(2)/main.o: build/csrc/spinel_rev.h
$(2)/codegen_util.o: build/csrc/sp_rt_names.h
$(1): $$(patsubst build/csrc/%.o,$(2)/%.o,$$(SPINEL_OBJ)) $(4) $(5) build/csrc/re_lit_check.o $$(RE_OBJ) $$(PRISM_LIB) $$(INLINE_RBS_LIBS) $$(PLATFORM_OBJ)
	$$(CC) $$(CFLAGS) $(6) $$^ $$(PLATFORM_LIBS) -lm $$(LDFLAGS) $$(SPINEL_LDFLAGS) $(7) -o $$@
endef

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
$(eval $(call SPINEL_VARIANT_RULES,$(SPINEL_WORK),build/csrc-work,-O1 -DSP_WORK_COUNT,,$$(SP_PARSE_OBJ),,))

# The compiler again with SP_EMIT_TRACE and -finstrument-functions, for
# tools/emit_trace.rb: the C compiler calls a hook at every function entry and
# exit of src/, and src/emit_trace.c (compiled only here) writes them to the
# file SPINEL_EMIT_TRACE names, with a marker for each call and statement the
# code generator starts. The tool prints which emitters produced a call's C
# and which arm of emit_call_body's chain took it. The parser's side, prism
# and the regexp engine are linked as they are. Not built by default: the
# hooks make it several times slower, so it is for looking at one program.
SPINEL_TRACE = build/spinel-trace
$(eval $(call SPINEL_VARIANT_RULES,$(SPINEL_TRACE),build/csrc-trace,-O1 -finstrument-functions -DSP_EMIT_TRACE,build/csrc-trace/emit_trace.o,$$(SP_PARSE_OBJ),,$$(SPINEL_TRACE_LIBS)))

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
SP_PARSE_SAN_COMMON_OBJ = $(patsubst build/csrc/%.o,build/csrc-san/%.o,$(SP_PARSE_COMMON_OBJ))
SP_PARSE_SAN_OBJ = $(SP_PARSE_SAN_COMMON_OBJ) build/csrc-san/inline_rbs.o
build/csrc-san/spinel_parse.o: src/boot_tables.inc
$(SP_PARSE_SAN_COMMON_OBJ): build/csrc-san/%.o: src/%.c $(PRISM_LIB) | build/csrc
	@mkdir -p build/csrc-san
	$(CC) $(CFLAGS) $(SPINEL_DEPFLAGS) $(SAN_FLAGS) -Werror=return-type -Werror=implicit-function-declaration $(PRISM_FLAGS) -Isrc -I$(PRISM_INC) -c $< -o $@
build/csrc-san/inline_rbs.o: src/inline_rbs.c $(PRISM_LIB) build/csrc/.rbs-cfg $(wildcard $(RBS_INC)/rbs/parser.h) | build/csrc
	@mkdir -p build/csrc-san
	$(CC) $(CFLAGS) $(SPINEL_DEPFLAGS) $(SAN_FLAGS) -Werror=return-type -Werror=implicit-function-declaration $(PRISM_FLAGS) -Isrc -I$(PRISM_INC) $(INLINE_RBS_CFLAGS) -c $< -o $@
$(eval $(call SPINEL_VARIANT_RULES,$(SPINEL_SAN),build/csrc-san,$$(SAN_FLAGS),,$$(SP_PARSE_SAN_OBJ),$$(SAN_FLAGS),))
SPINEL_VARIANT_OBJS += $(SP_PARSE_SAN_OBJ)
SPINEL_VARIANT_DEPS := $(wildcard $(SPINEL_VARIANT_OBJS:.o=.d))
$(filter-out $(SPINEL_VARIANT_DEPS:.d=.o),$(SPINEL_VARIANT_OBJS)): FORCE
-include $(SPINEL_VARIANT_DEPS)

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

# The extractor must sit beside $(SPINEL) before any --rbs check compiles.
rbs-seed-extractor: $(SPINEL) $(RBS_EXTRACT_BIN)
	@cp -f $(RBS_EXTRACT_BIN) $(dir $(SPINEL))spinel_rbs_extract
endif

# ---- Runtime library (regexp + bigint + …) ----

# RE_CASE_FLAGS: the Unicode tables the regexp engine carries. Either of
# -DRE_NO_UNICODE_CASE and -DRE_NO_UNICODE_CTYPE is mruby's MRB_USE_ASCII_CTYPE
# build (lib/regexp/shim/mruby.h): ASCII-only /i folding, POSIX brackets and
# word boundaries, without the case, type and property tables (a category or
# an emoji property is then refused).
RE_CASE_FLAGS ?=
# On every object of the host's runtime, and on none built by emcc or for WASI.
# RT_NO_SPEC_CALLS is probed (and cached) in the probe block near the top.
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
# Compile one package source packages/$(1)/$(2).c in all four host variants:
# plain, threaded (_mt), PIC (_pic), and threaded PIC (_mt_pic).
define PKG_SRC_RULES
packages/$(1)/$(2).o: packages/$(1)/$(2).c $$(wildcard packages/$(1)/*.h) $$(PKG_NATIVE_HDRS)
	$$(CC) -c $$(COPT) -Wno-all $$(SEC_FLAGS) $$(RT_WERROR) $$(PKG_CPPFLAGS_$(1)) -Ilib -Ipackages/$(1) $$< -o $$@
packages/$(1)/$(2)_mt.o: packages/$(1)/$(2).c $$(wildcard packages/$(1)/*.h) $$(PKG_NATIVE_HDRS)
	$$(CC) -c $$(COPT) -Wno-all $$(SEC_FLAGS) $$(RT_WERROR) $$(PKG_MT_FLAGS) $$(PKG_CPPFLAGS_$(1)) -Ilib -Ipackages/$(1) $$< -o $$@
packages/$(1)/$(2)_pic.o: packages/$(1)/$(2).c $$(wildcard packages/$(1)/*.h) $$(PKG_NATIVE_HDRS)
	$$(CC) -c $$(COPT) -Wno-all $$(SEC_FLAGS) $$(RT_WERROR) $$(PIC_DEF) $$(PKG_CPPFLAGS_$(1)) -Ilib -Ipackages/$(1) $$< -o $$@
packages/$(1)/$(2)_mt_pic.o: packages/$(1)/$(2).c $$(wildcard packages/$(1)/*.h) $$(PKG_NATIVE_HDRS)
	$$(CC) -c $$(COPT) -Wno-all $$(SEC_FLAGS) $$(RT_WERROR) $$(MT_PIC_DEF) $$(PKG_CPPFLAGS_$(1)) -Ilib -Ipackages/$(1) $$< -o $$@
endef
$(foreach p,$(PKG_NATIVE_PKGS),$(eval $(call PKG_SRC_RULES,$(p),sp_$(p))))
$(eval $(call PKG_SRC_RULES,openssl,sp_openssl_ssl))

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

RT_MEMBERS = sp_bigint sp_crypto sp_pack sp_time sp_core sp_net sp_system sp_gc sp_slab sp_alloc sp_dtoa sp_marshal sp_format sp_format_nf sp_string sp_inspect sp_poly_cold sp_poly_ops sp_open_eq sp_array sp_str sp_str_cold sp_str_crypt sp_hash sp_proc sp_exc sp_re sp_random sp_fiber sp_sched sp_io sp_iobuffer sp_cold sp_enum_str sp_process sp_process_status sp_rtclass sp_rtconst sp_dsend sp_core_methods

# Opt-in runtime for carried C extensions. The regular archive has no hook
# branches or extension state, preserving its instruction stream.
.PHONY: cext-runtime cext-gc-test cext-compiler-test cext-threads-test
cext-runtime: lib/libspinel_cext_rt.a
CEXT_HDRS = $(RT_HDRS) lib/sp_cext.h include/ruby.h include/ruby/thread.h
CEXT_EXTRA_MEMBERS = sp_cext sp_cext_exc sp_cext_bridge sp_cext_thread
build/cext/%.o: lib/%.c $(CEXT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) $(SEC_FLAGS) -DSP_CEXT -Iinclude -Ilib $< -o $@
lib/libspinel_cext_rt.a: $(RE_OBJ) $(addprefix build/,$(addsuffix .o,$(filter-out sp_gc sp_exc sp_poly_cold sp_poly_ops,$(RT_MEMBERS)))) $(addprefix build/cext/,sp_poly_cold.o sp_poly_ops.o sp_gc.o sp_exc.o $(addsuffix .o,$(CEXT_EXTRA_MEMBERS))) $(PLATFORM_OBJ)
	@rm -f $@
	$(AR_DET) ar rcs $@ $^

# Threaded extensions are an opt-in runtime; ordinary MT objects stay unchanged.
build/cext-mt/%.o: lib/%.c $(CEXT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(COPT) -Wno-all $(SEC_FLAGS) $(MT_DEF) -DSP_CEXT -Iinclude -Ilib -Ilib/regexp -Ilib/regexp/shim $< -o $@
lib/libspinel_cext_rt_mt.a: $(RE_MT_OBJ) $(addprefix build/cext-mt/,$(addsuffix .o,$(RT_MEMBERS) $(CEXT_EXTRA_MEMBERS))) $(PLATFORM_MT_OBJ)
	@rm -f $@
	$(AR_DET) ar rcs $@ $^

define CEXT_RUN_WITH_CRUBY
r=$$(sh tools/gate-ruby) || { echo "$(1): skipped (no Ruby 4.0 or later; set GATE_RUBY)"; exit 0; }; \
RH=$$("$$r" -rrbconfig -e 'print RbConfig::CONFIG["rubyhdrdir"]'); \
if [ ! -f "$$RH/ruby.h" ]; then echo "$(1): skipped (no ruby.h)"; exit 0; fi; \
$(2)
endef

# Its output is checked against CRuby's, so it needs a Ruby 4.0 (GATE_RUBY or
# PATH) and is skipped without one.
cext-compiler-test: $(SPINEL) lib/libspinel_rt.a lib/libspinel_cext_rt.a
	@$(call CEXT_RUN_WITH_CRUBY,$@,CC="$(CC)" "$$r" test/cext/compiler-test.rb && CC="$(CC)" "$$r" test/cext/send-test.rb && CC="$(CC)" "$$r" test/cext/api-test.rb)

# The lock test needs only a C compiler; threads-test.rb checks against CRuby,
# so it needs a Ruby 4.0 (GATE_RUBY or PATH) and is skipped without one.
cext-threads-test: $(SPINEL) lib/libspinel_cext_rt.a lib/libspinel_cext_rt_mt.a
	$(CC) -O2 -DSP_CEXT -DSP_THREADS -Iinclude -Ilib test/cext/threads/lock.c lib/sp_cext_thread.c -pthread -o build/cext/cxl-lock-test
	./build/cext/cxl-lock-test
	@$(call CEXT_RUN_WITH_CRUBY,$@,CC="$(CC)" "$$r" test/cext/threads-test.rb)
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
$(eval $(call RT_VARIANT_RULES,$(SP_RT_NOEXC_LIB),build/noexc,$$(COPT),-DSP_EXC_ABORT,,$$(PLATFORM_OBJ),$$(RE_OBJ)))
$(eval $(call RT_VARIANT_RULES,$(SP_RT_NOEXC_REPORT_LIB),build/noexc-report,$$(COPT),-DSP_EXC_ABORT -DSP_EXC_ABORT_REPORT,,$$(PLATFORM_OBJ),$$(RE_OBJ)))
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

# Bundled package PIC objects (compile rules generated above by PKG_SRC_RULES).
BUNDLED_NATIVE_PIC_OBJS = $(BUNDLED_NATIVE_OBJS:.o=_pic.o)
BUNDLED_NATIVE_MT_PIC_OBJS = $(BUNDLED_NATIVE_OBJS:.o=_mt_pic.o)

runtime-pic: $(BUNDLED_NATIVE_PIC_OBJS) $(BUNDLED_NATIVE_MT_PIC_OBJS)

# ---- ThreadSanitizer build of the threaded runtime (Phase 1 validation) ----
# Not built by default (TSan slows the build and binary); `make tsan-archive` on demand.
SP_RT_MT_TSAN_LIB = lib/libspinel_rt_mt_tsan.a
TSAN_DEF = $(MT_DEF) -fsanitize=thread -g
$(eval $(call RT_VARIANT_RULES,$(SP_RT_MT_TSAN_LIB),build/mt-tsan,-O1,$$(TSAN_DEF),,))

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

# More-specific subdirectories (mt/, packages/, packages-mt/) precede generic
# $(RT_SAN_DIR)/%.o for GNU Make 3.81 pattern matching.
$(eval $(call RT_VARIANT_RULES,$(SP_RT_MT_SAN_LIB),$(RT_SAN_DIR)/mt,$$(RT_SAN_COPT),$$(MT_DEF),,))
# a package's C beside its own headers, with the system headers openssl and
# ffi are glue over (the flags of each package's rule above, together)
$(RT_SAN_DIR)/packages/%.o: packages/%.c $(RT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(RT_SAN_COPT) -Wno-all $(SEC_FLAGS) $(OPENSSL_CPPFLAGS) $(LIBFFI_CPPFLAGS) -Ilib -I$(<D) $< -o $@
$(RT_SAN_DIR)/packages-mt/%.o: packages/%.c $(RT_HDRS)
	@mkdir -p $(@D)
	$(CC) -c $(RT_SAN_COPT) -Wno-all $(SEC_FLAGS) $(PKG_MT_FLAGS) $(OPENSSL_CPPFLAGS) $(LIBFFI_CPPFLAGS) -Ilib -I$(<D) $< -o $@
$(eval $(call RT_VARIANT_RULES,$(SP_RT_SAN_LIB),$(RT_SAN_DIR),$$(RT_SAN_COPT),,,))

RT_DEP_OBJS := $(foreach dir,$(RT_DEP_DIRS),$(patsubst lib/%.c,$(dir)/%.o,$(wildcard lib/*.c)))
RT_DEPS := $(wildcard $(RT_DEP_OBJS:.o=.d))
$(filter-out $(RT_DEPS:.d=.o),$(RT_DEP_OBJS)): FORCE
-include $(RT_DEPS)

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

# The .rb files directly in the directories $(1), as tools/corpus.sh lists
# them. /dev/null keeps a grep that xargs runs on no file from reading its
# stdin.
rb_files = tools/corpus.sh $(1)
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
	$(UPDATE_IF_CHANGED)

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
bin/spinel-cext-build: tools/cext-record.rb tools/cext-extconf.rb tools/spin/toml.rb tools/cext/recorder.c tools/cext/recorder.h include/ruby.h lib/libspinel_cext_rt.a lib/libspinel_cext_rt_mt.a

# The builds, gate driver, non-corpus verifiers and OpenSSL prefix probes need
# no corpus scan. gate-legs and any mixed invocation with a test goal still load
# mk/test.mk.
SP_NO_TEST_MK_GOALS := $(SP_NON_BUILD_GOALS) all deps regexp $(SPINEL) $(SPINEL_NO_RBS) \
    $(SPINEL_WORK) $(SPINEL_TRACE) $(SPINEL_SAN) $(SPINEL_TIMEOUT) $(RBS_EXTRACT_BIN) rbs_extract \
    tools bin/spin $(TOOL_BINS) bundled-cext pgo dist install fluxpinel \
    gate gate-full gate-nightly check openssl-prefix-show \
    $(SP_RT_LIB) $(SP_RT_MT_LIB) $(SP_RT_NOGC_LIB) $(SP_RT_MT_NOGC_LIB) \
    $(SP_RT_NOEXC_LIB) $(SP_RT_NOEXC_REPORT_LIB) $(SP_RT_PIC_LIB) $(SP_RT_MT_PIC_LIB) $(SP_RT_MT_TSAN_LIB) \
    lib/libspinel_cext_rt.a lib/libspinel_cext_rt_mt.a lib/libspinel_cext_rec.a \
    noexc-runtimes runtime-pic tsan-archive cext-runtime cext-recorder \
    cext-header-test cext-gc-test cext-exceptions-test cext-compiler-test cext-threads-test cext-recorder-test cext-build-test \
    wasm-rt wasm-test emscripten-rt emscripten-test newlib-test \
    infer-test infer-test-1 infer-test-2 infer-test-3 scale-test \
    decl-test ty-setter-check traits-check-test bop-arity-check-test bop-features-check-test \
    bop-share-check-test bop-callbacks-test value-pos-test value-origin-test implied-calls-test \
    lower-rows-check poly-cold-test mcu-defines-check float32-check emit-trace-test \
    alloc-report-test collect-errors-test refusals-corpus-test source-marker-test magic-comment-test \
    load-graph-test parse-warnings-test parse-errors-test signal-default-test signal-safe-test \
    timing-test shadow-check plan-check-test method-table-check repr-check-test arm-check-test \
    run-scale-test share-verify-test spin-check boxed-arms-check respond-to-audit \
    process-clock-test process-fork-fail-test thread-exit-status-test imemo-shadow-test imemo-shadow-corpus \
    runtime-gvar-check line-map-check unit-stability-test exceptions-abort-test incremental-test incremental-bench \
    doctor-test bisect-test reduce-test diff-test run-test \
    $(SPINEL_DEP_OBJS) build/csrc/re_lit_check.o
ifneq ($(filter-out $(SP_NO_TEST_MK_GOALS),$(MAKECMDGOALS)),)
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
	+@$(MAKE) --no-print-directory alloc-report-test infer-test collect-errors-test spin-check diff-test run-test traits-check-test ty-setter-check node-fields-check route-audit entry-names-check arch-kpi-check imemo-shadow-test bop-arity-check-test bop-features-check-test bop-callbacks-test bop-share-check-test poly-cold-test share-strings-test wrap-test process-clock-test process-fork-fail-test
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

# Generated compiler table check/regen pairs. Each generator takes `--check`
# and `--write`; $(3)=1 passes PRISM_CONFIG and requires $(PRISM_DIR)/config.yml
# on `--check`, $(3)=2 passes PRISM_CONFIG without requiring config.yml.
VALUE_EDGES_RUBY ?= ruby
define GEN_TABLE_RULES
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
