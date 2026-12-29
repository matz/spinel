# Shared build configuration for Spinel.
#
# Included by ./Makefile (the C compiler + test/bench harness). Keep only
# toolchain-level knobs here; target rules live in the Makefile.

# Machine-local overrides (gitignored). Lets a developer set OPT/CC/etc.
# without editing committed defaults. A command-line `make VAR=...` still wins.
-include $(dir $(lastword $(MAKEFILE_LIST)))local.mk

CC       ?= cc
# Pure maintenance / static-check goals that never invoke $(CC) or test rules.
SP_NON_BUILD_GOALS := clean uninstall hooks \
  arch-kpi-check arch-kpi-report entry-names-check node-fields-check \
  boxed-methods-check gen-respond-to-tables-test \
  value-edges-check value-edges-regen implied-calls-check implied-calls-regen \
  node-kinds-check node-kinds-regen package-facts-check package-facts-regen \
  boot-tables-check boot-tables-regen bop-callbacks-check share-spec-check \
  arity-spec-check builtin-method-tables-check builtin-method-tables-regen
SP_SKIP_PROBES := $(if $(MAKECMDGOALS),$(if $(filter-out $(SP_NON_BUILD_GOALS),$(MAKECMDGOALS)),,1))

# Host OS and logical CPU count, probed once at the top level and inherited
# by sub-makes.
ifeq ($(strip $(HOST_UNAME)),)
  export HOST_UNAME := $(shell uname -s)
endif
ifeq ($(strip $(NPROC)),)
  export NPROC := $(shell getconf _NPROCESSORS_ONLN 2>/dev/null || nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)
endif

# A native Windows build (MinGW-w64 gcc, as MSYS2 and RubyInstaller ship it),
# or a cross-build for Windows from another host (CC=x86_64-w64-mingw32-gcc),
# sets its toolchain and the lib/win32 shim up in
# win32.mk; elsewhere every PLATFORM_ variable is empty.
IS_WINDOWS := $(if $(filter Windows_NT,$(OS))$(findstring -w64-mingw32-,$(CC)),1,)
ifneq ($(IS_WINDOWS),)
include $(dir $(lastword $(MAKEFILE_LIST)))win32.mk
endif
# Auto-wrap CC with sccache or ccache when present. Skip when CC is
# already wrapped -- the substring guard catches both "ccache" and
# "sccache" since "ccache" is a substring of "sccache", so CI's
# `CC=sccache <cc>` env stays untouched. NO_CCACHE=1 opts out.
# `override` is required so that a command-line `make CC=gcc` is also
# wrapped -- without it the wrap would be silently ignored.
ifeq (,$(SP_SKIP_PROBES))
ifeq (,$(findstring ccache,$(CC)))
ifeq (,$(NO_CCACHE))
  CCACHE_BIN := $(shell command -v sccache 2>/dev/null || command -v ccache 2>/dev/null)
  ifneq (,$(CCACHE_BIN))
    override CC := $(CCACHE_BIN) $(CC)
  endif
endif
endif
endif

# Optimization level for the C compiles driven by the test/bench harness
# (each .rb gets parsed → codegen → cc'd → run). CI overrides this to -O0
# to cut cc time; locally -O2 keeps the test binaries reasonable-speed.
# `-Wno-alloc-size-larger-than` silences a gcc 13+ paranoia warning on the
# inlined `h->cap *= 2` in sp_*Hash_grow; `-Wno-unknown-warning-option`
# keeps clang (which lacks that flag) from turning it into a -Werror fail.
# `-Wno-format-truncation` silences gcc's FORTIFY-driven paranoia on benign
# `snprintf(buf, sizeof buf, "@%s", name)` ivar/path builds (the buffers are
# sized for real identifiers; the warning fires independently of -Wall under
# _FORTIFY_SOURCE, so -Wno-all does not cover it). clang lacks the flag and
# ignores it via -Wno-unknown-warning-option above.
OPT     ?= $(COPT)
# String#crypt is libc crypt(3): glibc, FreeBSD and NetBSD keep it in
# libcrypt (macOS and OpenBSD have it in libc). --as-needed drops the DSO
# when a program never calls it -- asked for on Linux, since a linker without
# it by default (Fedora's, RHEL's) made libcrypt a dependency of bin/spinel,
# which calls no crypt(3), and a bin/spinel built there then failed to
# start on a system with another libcrypt soname. --push-state and
# --pop-state (GNU ld 2.26 and later: RHEL 8 has 2.30) put the linker's own
# policy back for whatever follows on the line.
ifeq ($(HOST_UNAME),Linux)
LDFLAGS += -Wl,--push-state,--as-needed -lcrypt -Wl,--pop-state
# Android's libc has backtrace(3) from API 33 and posix_spawn(3), which the
# compiler calls, from API 28; Termux's libandroid-* have them for older ones
ifeq ($(shell uname -o 2>/dev/null),Android)
LDFLAGS += -landroid-execinfo -landroid-spawn
endif
else ifneq ($(filter FreeBSD NetBSD,$(HOST_UNAME)),)
LDFLAGS += -lcrypt
else ifeq ($(HOST_UNAME),OpenBSD)
# backtrace(3), which the runtime archive calls, is libexecinfo's on OpenBSD
LDFLAGS += -lexecinfo
endif
# A Float `a * b - c` is two IEEE operations in Ruby, each rounded to
# double; clang (-ffp-contract=on) and gcc (=fast) fuse the pair written in
# one C expression into a single fused multiply-add that rounds once, and
# the program answers a double a few ULP from CRuby's, silently. Off on
# every C line: CFLAGS (the PCH, the tests, optcarrot) and SEC_FLAGS (the
# runtime objects, the packages, bench) -- src/main.c says the same on the
# generated program's own command line.
FP_FLAGS = -ffp-contract=off
CFLAGS   = $(OPT) -Wno-all -Wno-unknown-warning-option -Wno-alloc-size-larger-than -Wno-format-truncation $(FP_FLAGS) $(PLATFORM_FLAGS)

# The product build -- bin/spinel, libspinel_rt.a, and the generated
# programs -- uses CFLAGS and never used LTO, so there is no LTO toggle.

# What src/main.c gives the generated program's own command line beyond
# the flags above, for the test harness's compile of it: every NULL test
# kept, so a read the C compiler drops does not make it take nil for set.
GEN_FLAGS = -fno-delete-null-pointer-checks $(CC_COLD_FLAGS)

# Single preprocessor probe for compiler family, version, pointer width, and
# i386 target (replaces 3-4 separate `$(CC) -dM -E -` invocations).
ifeq (,$(SP_SKIP_PROBES))
  CC_PROBE := $(shell echo | $(CC) -dM -E - 2>/dev/null | awk '/__clang__/{c=1} /__apple_build_version__/{a=1} /__i386__/{i=1} $$2=="__GNUC__"{g=$$3} $$2=="__SIZEOF_POINTER__"{p=$$3*8} END{printf "%d %d %d %d %d", c+0, g+0, a+0, p+0, i+0}')
  CC_IS_CLANG := $(word 1,$(CC_PROBE))
  CC_GNUC := $(word 2,$(CC_PROBE))
  CC_IS_APPLE_CLANG := $(word 3,$(CC_PROBE))
  CC_PTR_BITS := $(word 4,$(CC_PROBE))
  CC_IS_I386 := $(word 5,$(CC_PROBE))
endif

# gcc 11 and 12 drop the condition of a call that has to run in some functions
# with a setjmp (a wrong answer, no warning): -ftree-dce does it, on code that
# -ftree-sra has shaped. gcc 9 and 13 and clang do not. src/main.c gives the
# generated program the same.
ifeq ($(origin CC_DCE_FLAGS),undefined)
  CC_DCE_FLAGS := $(if $(filter 0,$(CC_IS_CLANG)),$(if $(filter 11 12,$(CC_GNUC)),-fno-tree-sra -fno-tree-dce))
endif

# Apple's clang splits cold paths off into functions the linker places after
# sp_fiber_text_end, where a fault on nil is not raised. src/main.c gives the
# generated program the same.
ifeq ($(origin CC_COLD_FLAGS),undefined)
  CC_COLD_FLAGS := $(if $(filter 1,$(CC_IS_APPLE_CLANG)),$(shell $(CC) -Xclang -fno-split-cold-code -E -x c /dev/null >/dev/null 2>&1 && echo -Xclang -fno-split-cold-code))
endif

# Per-function sections let the linker strip unused bigint/regexp code.
SEC_FLAGS = -ffunction-sections -fdata-sections $(FP_FLAGS) $(CC_DCE_FLAGS) $(CC_COLD_FLAGS) $(PLATFORM_FLAGS)
# The same for the wasm and Emscripten compiles, whose compilers are not $(CC).
CROSS_SEC_FLAGS = $(subst -Xclang -fno-split-cold-code,,$(SEC_FLAGS))
# The target's word width, asked of the C compiler: 32 or 64. A 32-bit
# target (`make CC='cc -m32'` on a 64-bit host, or a 32-bit host) gets a
# 32-bit sp_int (lib/sp_types.h) and two things a Ruby needs there: 64-bit
# time_t and file offsets on glibc, and IEEE double arithmetic on i386, whose
# x87 unit rounds every intermediate at 80 bits otherwise (3.7.round(1) came
# out 3.8). Tests that assume a 64-bit Integer are filtered by the width
# (see TESTS in the Makefile).
ifeq ($(origin SPINEL_INT_BITS),undefined)
  SPINEL_INT_BITS := $(if $(filter-out 0,$(CC_PTR_BITS)),$(CC_PTR_BITS))
endif
ifeq ($(SPINEL_INT_BITS),32)
  SEC_FLAGS += -D_TIME_BITS=64 -D_FILE_OFFSET_BITS=64
  ifeq ($(CC_IS_I386),1)
    SEC_FLAGS += -msse2 -mfpmath=sse
  endif
endif
# Apple ld64 spells dead-code stripping --dead_strip; GNU ld --gc-sections.
ifeq ($(HOST_UNAME),Darwin)
  GC_FLAGS = -Wl,-dead_strip
else
  GC_FLAGS = -Wl,--gc-sections
endif

# Wrapper around the system `timeout` that always returns GNU coreutils'
# exit code (124 on timeout), regardless of which `timeout` is on PATH.
# The bench target keys on 124 to mark a run as SKIP; busybox uses 143
# and BSDs use 399, which would be misclassified. Built once from C. The
# seconds it takes are CPU seconds of the command, with a backstop on the clock
# of six times as many (scripts/spinel-timeout.c).
# It is a build ARTEFACT, so it belongs under build/ with the rest of them --
# not beside its source in scripts/, where it would need its own ignore rule
# and would survive `make clean`.
#
# TIMEOUT_BIN stays defined because targets still test it, but it can no longer
# be empty: the wrapper is always built, so the "no time limit" warning those
# checks print is now unreachable. It is left in place rather than deleted --
# it is one line, and it is the thing to restore if the wrapper ever becomes
# optional again.
SPINEL_TIMEOUT := build/spinel-timeout
TIMEOUT_BIN := $(SPINEL_TIMEOUT)
TIMEOUT10 := $(SPINEL_TIMEOUT) 10
TIMEOUT60 := $(SPINEL_TIMEOUT) 60

# Default to a parallel build at the logical CPU count, unless the
# invocation already asked for a job count. Applied ONLY at the top level
# (MAKELEVEL 0): a sub-make inherits the parent's jobserver, and forcing
# -j again in a sub-make's MAKEFLAGS triggers GNU Make's "-j forced in
# makefile: resetting jobserver mode" warning (the --jobserver-auth flag
# isn't visible in MAKEFLAGS at sub-make parse time, so a plain -j guard
# can't see it -- MAKELEVEL is the reliable discriminator). A command-line
# -jN still wins by precedence; the env form `MAKEFLAGS=-jN` is honored
# by the inner guard.
ifeq ($(MAKELEVEL),0)
ifeq (,$(filter -j%,$(MAKEFLAGS))$(findstring j,$(firstword -$(MAKEFLAGS))))
  MAKEFLAGS += -j$(NPROC)
endif
endif

# Reference Ruby for test/bench output comparison. Override on the command
# line to use a freshly-built interpreter, e.g. `REF_RUBY=miniruby make test`.
REF_RUBY ?= ruby

# $(call CROSS_RT_VARIANT,CC_VAR,AR_VAR,SHIM_DIR,SHIM_SRC_VAR,SHIM_HDRS_VAR,DIR,ARCHIVE,FLAGS,EXTRA_MEMBERS)
# Pattern rules and archive target for one cross-compiled runtime variant
# (shared by mk/wasm.mk and mk/emscripten.mk).
define CROSS_RT_VARIANT
build/$(6)/regexp/%.o: lib/regexp/%.c $$(RE_HDRS)
	@mkdir -p $$(@D)
	$$($(1)) -c $$(COPT) $$(CROSS_SEC_FLAGS) $$(RE_CASE_FLAGS) $(8) -Ilib/regexp -Ilib/regexp/shim $$< -o $$@

build/$(6)/$(3)/%.o: lib/$(3)/%.c $$(if $(5),$$($(5)))
	@mkdir -p $$(@D)
	$$($(1)) -c $$(COPT) -Wno-all $$(CROSS_SEC_FLAGS) $(8) -Ilib $$< -o $$@

build/$(6)/%.o: lib/%.c $$(RT_HDRS) $$(if $(5),$$($(5)))
	@mkdir -p $$(@D)
	$$($(1)) -c $$(COPT) -Wno-all $$(CROSS_SEC_FLAGS) $(8) -Ilib -Ilib/regexp -Ilib/regexp/shim $$< -o $$@

$(7): $$(patsubst lib/regexp/%.c,build/$(6)/regexp/%.o,$$(RE_SRC)) \
      $$(patsubst lib/$(3)/%.c,build/$(6)/$(3)/%.o,$$($(4))) \
      $$(addprefix build/$(6)/,$$(addsuffix .o,$$(RT_MEMBERS) $(9)))
	@mkdir -p $$(@D)
	rm -f $$@ && $$($(2)) rcs $$@ $$^
endef

# $(call CROSS_PKG_RULES,SUFFIX,CC_VAR,CFLAGS_VAR,NOEXC_CFLAGS_VAR,EXTRA_HDRS_VAR)
# Bundled package object rules for cross-compiled targets (normal + noexc).
CROSS_PKG_BASE_HDRS = lib/spinel/runtime.h lib/sp_string.h lib/sp_dtoa.h lib/sp_alloc.h lib/sp_gc.h lib/sp_types.h lib/sp_setjmp.h
define CROSS_PKG_RULES
packages/%_$(1).o: packages/%.c $$(CROSS_PKG_BASE_HDRS) $$(if $(5),$$($(5)))
	$$($(2)) -c $$(COPT) -Wno-all $$(CROSS_SEC_FLAGS) $$($(3)) -Ilib -I$$(@D) $$< -o $$@

packages/%_$(1)_noexc.o: packages/%.c $$(CROSS_PKG_BASE_HDRS) $$(if $(5),$$($(5)))
	$$($(2)) -c $$(COPT) -Wno-all $$(CROSS_SEC_FLAGS) $$($(4)) -Ilib -I$$(@D) $$< -o $$@
endef
