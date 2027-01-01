# Fluxpinel: an interpreter on the spinel runtime.
#
#   make deps   build the spinel of this repository, then make libs
#   make libs   fetch the Ruby libraries of --irb at the versions of
#               IRB_LIBS into deps/libs
#   make gems   install the gems of the Gemfile, which the tests need,
#               into the Ruby that runs make
#   make        build build/fluxpinel
#   make test   run test/*.rb under CRuby and Fluxpinel and compare, once as is
#               and once under the GC stress and verify modes of spinel, and
#               run the cases of the command line (test/cli.rb), a binary
#               that moved with its files (test/relocate.rb), `spinel
#               run` and `spinel irb` (test/spinel_run.rb), the sessions of
#               IRB (test/irb.rb) and IRB on a pseudo terminal
#               (test/irb_tty.rb)
#   make oracle run the spinel test corpus under CRuby, Fluxpinel and AOT
#   make agree  run the spinel test corpus under Fluxpinel only and write
#               the tests that give the CRuby answer to
#               tools/oracle_agree.txt; do the same for the programs that
#               spinel refuses (tools/reject_agree.txt)
#   make regress
#               run the tests of tools/oracle_agree.txt under Fluxpinel
#               only, and the programs of tools/reject_agree.txt
#   make test-embed
#               build with the libraries in the binary (EMBED=1) and run
#               the tests on that build
#   make install PREFIX=dir
#               build for dir and put the command and its files there
#   make test-install
#               install into build/install/prefix and check the result
#   make pregen write the files that only a CRuby makes to pregen/, for a
#               build with no CRuby (BOOTSTRAP=1)
#   make test-bootstrap
#               build with BOOTSTRAP=1 and no ruby on PATH, and check the
#               result
#   make dist   write the source archive build/dist/fluxpinel-VERSION.tar.gz,
#               which builds with no git, no CRuby and no network
#   make test-dist
#               make the archive, install from it with no ruby, git or
#               curl on PATH, and check the result
#   make rbenv-def
#               write the definition of this version for ruby-build to
#               share/ruby-build, from the archive of make dist
#   make test-rbenv
#               install with ruby-build from the archive and the
#               definition, and check the result
#   make why M=name
#               tell why Fluxpinel has, or does not have, the builtin
#               method name: the rows of spinel and their wrappers
#   make gem-oracle
#               load the packages of spinel and the files of the libraries
#               of --irb under Fluxpinel, and report the first failure of
#               each
#   make optcarrot
#               run optcarrot under CRuby and Fluxpinel and compare the
#               checksums (OPTCARROT_FRAMES=n for a short run)
#
# SPINEL points at a built spinel checkout: the repository that holds this
# directory, by default. Set it in config.mk (not tracked) to use another
# one, e.g. `SPINEL = $(HOME)/src/spinel`.

-include config.mk
# A source archive (make dist) has the file .fluxpinel-dist, which holds
# the commit of its spinel source, and the source in deps/spinel. A build
# there has no git and no CRuby: it is a bootstrap build, it builds the
# spinel of deps/spinel first (SPINEL_BUILT), and it reads the commit from
# the file.
DIST_MARK := $(wildcard .fluxpinel-dist)
ifneq ($(DIST_MARK),)
SPINEL ?= $(CURDIR)/deps/spinel
BOOTSTRAP ?= 1
SPINEL_BUILT = $(SPINEL)/.fluxpinel-built
else
SPINEL ?= $(abspath $(CURDIR)/..)
SPINEL_BUILT =
ifeq ($(filter deps gems libs clean,$(MAKECMDGOALS)),)
ifeq ($(wildcard $(SPINEL)/lib/libspinel_rt.a),)
$(error The spinel of $(SPINEL) is not built. Run `make deps`)
endif
endif
endif
# Windows (MSYS2, with OS=Windows_NT as spinel's win32.mk takes it): the
# compiler, the ruby of the tools and the binary are native programs, which
# read C:/x and not the /c/x of the make of MSYS. The flags of the platform
# are below, after HOST_OS.
ifeq ($(OS),Windows_NT)
override SPINEL := $(shell cygpath -m '$(SPINEL)')
override CURDIR := $(shell cygpath -m '$(CURDIR)')
endif
# The name of the source of spinel that this build reads: the tree of its
# commit and its changes that are not committed, with the directory of
# Fluxpinel left out. A source archive has the commit of its spinel. A rule
# that reads the source of spinel as a whole has SPINEL_ID as a
# prerequisite: a change of spinel makes its target again, and a change of
# Fluxpinel alone does not.
ifneq ($(DIST_MARK),)
SPINEL_ID_NOW := $(shell cat .fluxpinel-dist)
else
SPINEL_ID_NOW := $(shell { git -C $(SPINEL) ls-tree HEAD | awk '$$4 != "$(notdir $(CURDIR))"'; \
                   git -C $(SPINEL) diff HEAD -- . ':(exclude)$(notdir $(CURDIR))'; } 2>/dev/null | \
                   git hash-object --stdin 2>/dev/null)
endif
CC ?= cc
BUILD = build
# RUBY runs the tools of the build (tools/*.rb). It is the ruby of PATH,
# or the first stage of a bootstrap build.
#
# BOOTSTRAP=1 builds with no CRuby, in two stages (docs/design.md, the
# build with no CRuby):
#
#   1. $(BUILD)/stage1/fluxpinel, a Fluxpinel with no FFI, from the files
#      of PREGEN (make pregen): the files that only a CRuby makes, and the
#      off.flags of the machine that made them.
#   2. $(BUILD)/fluxpinel. The first stage is its RUBY: it makes off.flags,
#      native.flags and gem_dirs.h for this machine.
#
# The first stage is a make of its own with BOOTSTRAP=stage1.
BOOTSTRAP ?= 0
PREGEN = pregen
STAGE1 = $(BUILD)/stage1
ifeq ($(BOOTSTRAP),0)
RUBY ?= ruby
RUBY_DEP =
else ifeq ($(BOOTSTRAP),stage1)
RUBY = false
RUBY_DEP =
else
RUBY = $(STAGE1)/fluxpinel
RUBY_DEP = $(STAGE1)/fluxpinel
endif
# The integer overflow mode of spinel: RAISE, WRAP or PROMOTE. It is a
# macro of spinel_rt.h, so one binary has one mode.
# INT_OVERFLOW is the mode of Fluxpinel alone. PROMOTE is the semantics of
# CRuby: an Integer that overflows becomes a Bignum.
# HOST_INT_OVERFLOW is the mode of a host build. Fluxpinel and the kernel
# are one TU there, so it is also the --int-overflow of spinel for the
# kernel. PROMOTE is the mode of a binary of xpin (XPIN_INT_OVERFLOW), so
# make test-host runs the tests in that mode. RAISE is the default of
# spinel.
INT_OVERFLOW ?= PROMOTE
HOST_INT_OVERFLOW ?= PROMOTE
# 1: the threaded runtime, which spinel links for a program that uses
# threads; its scheduler parks a green thread at sleep and at I/O. 0: the
# single-threaded runtime. Run `make clean` after a change.
THREADS ?= 1
ifeq ($(THREADS),1)
RT_ARCHIVE = $(SPINEL)/lib/libspinel_rt_mt.a
RT_CFLAGS = -DSP_THREADS -ftls-model=initial-exec
RT_LIBS = -lpthread
else
RT_ARCHIVE = $(SPINEL)/lib/libspinel_rt.a
RT_CFLAGS =
RT_LIBS =
endif
# 1: the FFI of spinel (ffi_func and its kin) at run time, through libffi.
# 0: no libffi, and an FFI declaration is a gap.
FFI ?= 1
ifeq ($(FFI),1)
# -rdynamic: an ffi_func with no ffi_lib can name a function of the runtime
# (sp_net_shell_capture), which dlsym finds only in the dynamic symbols
FFI_LIBS = -lffi -ldl -rdynamic
# the objects of the packages and the runtime functions that their
# native_func bindings name (tools/native_link.rb)
NATIVE_FLAGS = $(BUILD)/native.flags
else
FFI_LIBS =
NATIVE_FLAGS =
endif
# The version of Fluxpinel (VERSION: one integer, from 1 up) and the commit
# of the spinel checkout, for `fluxpinel -v`. The engine constants that
# spinel gives a program (RUBY_VERSION and its kin) come from the spinel
# source (tools/engine_flags.rb).
FX_VERSION := $(shell cat VERSION)
ifneq ($(DIST_MARK),)
FX_SPINEL_REV := $(shell cut -c1-9 .fluxpinel-dist)
else
FX_SPINEL_REV := $(shell git -C $(SPINEL) rev-parse --short=9 HEAD 2>/dev/null)
endif
ifeq ($(BOOTSTRAP),0)
FX_ENGINE_FLAGS := $(if $(wildcard $(SPINEL)/src/analyze.h),$(shell $(RUBY) tools/engine_flags.rb $(SPINEL)))
else
FX_ENGINE_FLAGS := $(shell cat $(PREGEN)/engine.flags)
endif
# The Ruby files of the libraries: the packages and the builtins of spinel,
# and lib/ of Fluxpinel. EMBED=0 reads them from these directories, whose
# paths go in the binary, so the binary runs on a machine that has them.
# EMBED=1 puts the files in the binary (tools/embed_gen.rb), under paths
# that no file system has: the binary reads no file of the three
# directories and runs on any machine. One build directory has one mode
# (the file embed_mode).
# EMBED_EXTRA adds directories of a program under EMBED=1, as NAME=DIR
# pairs: DIR/a/b.rb is /@fluxpinel/NAME/a/b.rb in the binary, for a require
# or a load of that path. Each .rb file under DIR goes in.
#
# PREFIX is the directory of an install (make install). A build with
# PREFIX reads the files from the directory that make install fills,
# FX_HOME, and not from the checkout: the binary runs with no checkout.
# One build directory has one PREFIX (the file prefix_mode).
EMBED ?= 0
EMBED_EXTRA ?=
PREFIX ?=
FX_HOME = $(PREFIX)/lib/fluxpinel
EMBED_DIRS = packages=$(SPINEL)/packages builtins=$(SPINEL)/builtins lib=lib
ifeq ($(EMBED),1)
LIB_DIR_FLAGS = -DFX_EMBED -DFX_PACKAGES_DIR='"/@fluxpinel/packages"' \
         -DFX_BUILTINS_DIR='"/@fluxpinel/builtins"' -DFX_LIB_DIR='"/@fluxpinel/lib"'
EMBED_INC = $(BUILD)/embed.inc
else ifneq ($(PREFIX),)
LIB_DIR_FLAGS = -DFX_PACKAGES_DIR='"$(FX_HOME)/spinel/packages"' \
         -DFX_BUILTINS_DIR='"$(FX_HOME)/spinel/builtins"' -DFX_LIB_DIR='"$(FX_HOME)/lib"' \
         -DFX_KIT_CONF='"$(KIT_CONF)"'
EMBED_INC =
else
LIB_DIR_FLAGS = -DFX_PACKAGES_DIR='"$(SPINEL)/packages"' -DFX_BUILTINS_DIR='"$(SPINEL)/builtins"' \
         -DFX_LIB_DIR='"$(CURDIR)/lib"' -DFX_KIT_CONF='"$(KIT_CONF)"'
EMBED_INC =
# In the spinel checkout, the binary also has the path of the checkout and
# its own path in it: a binary that moved with the files of the checkout
# (copied, or unpacked from an archive on another machine) reads them from
# the tree it is in (fx_relocated, src/load.c).
ifneq ($(filter $(SPINEL)/%,$(CURDIR)),)
FX_RELOCATABLE_BUILD = 1
LIB_DIR_FLAGS += -DFX_ROOT='"$(SPINEL)"' -DFX_ROOT_EXE='"$(patsubst $(SPINEL)/%,%,$(CURDIR))/$(BUILD)/fluxpinel"'
endif
endif
# The build kit: the files that `xpin build` needs to make a binary of the
# interpreter with a native part (docs/design.md, the build kit). They are
# the compiler of spinel, its runtime, the source of Fluxpinel and the
# files that this make generates. KIT_CONF names each one, and the path of
# KIT_CONF goes in the binary. In a checkout the kit is the checkout and
# the spinel of SPINEL. make install copies the kit to FX_HOME, and a build
# with PREFIX names the copies. A build with EMBED=1 has no kit.
ifneq ($(PREFIX),)
KIT = $(FX_HOME)/kit
KIT_SPINEL = $(FX_HOME)/spinel
KIT_GEN = $(KIT)/gen
KIT_CONF = $(KIT)/kit.conf
KIT_LIB = $(FX_HOME)/lib
KIT_IRB_LIBS = $(FX_HOME)/libs
else
KIT = $(CURDIR)
KIT_SPINEL = $(SPINEL)
KIT_GEN = $(CURDIR)/$(BUILD)
KIT_CONF = $(CURDIR)/$(BUILD)/kit.conf
KIT_LIB = $(CURDIR)/lib
KIT_IRB_LIBS = $(IRB_LIBS_DIR)
endif
# The three directories of the Ruby files of the libraries, which
# `xpin compile` puts in a binary (tools/embed_gen.rb). KIT_IRB_LIBS is
# the directory of the libraries of --irb, which `xpin compile --with-irb`
# puts in a binary too.
KIT_PACKAGES = $(KIT_SPINEL)/packages
KIT_BUILTINS = $(KIT_SPINEL)/builtins
# The runtime of spinel holds a String as its handle (SP_ONE_STRING).
BASE_CFLAGS = -O2 -g -std=gnu11 -ffp-contract=off -DSP_ONE_STRING $(RT_CFLAGS) \
         $(LIB_DIR_FLAGS) -DFX_FFI=$(FFI) \
         -DFX_VERSION='"$(FX_VERSION)"' -DFX_SPINEL_REV='"$(FX_SPINEL_REV)"' $(FX_ENGINE_FLAGS) $(FX_HOOK_LIB) $(FX_EXT_KW) $(FX_EXT_RECORD) \
         -Isrc -I$(BUILD) -I$(SPINEL)/lib -I$(SPINEL)/lib/regexp -I$(SPINEL)/vendor/prism/include
CFLAGS = $(BASE_CFLAGS) -DSP_INT_OVERFLOW_MODE_$(INT_OVERFLOW)
# spinel 268fb1885 moved the coerce and <=> hooks into the runtime library
# (sp_user_coerce_hook_lib, sp_obj_cmp_hook_lib): a runtime that has them reads
# the library's, so the unit installs both (SP_INSTALL_HOOK, src/object.c and
# src/array.c); one from before has only the unit's. Read off the header.
# The flag is in BASE_CFLAGS, so the host build has it too (HOST_CFLAGS).
FX_HOOK_LIB := $(if $(shell grep -l sp_user_coerce_hook_lib $(SPINEL)/lib/spinel_rt.h 2>/dev/null),-DFX_HOOK_LIB)
# A spinel whose table of --ext-class has the rows of the methods with
# keyword parameters, and the entry sp_ext_send_kw for them (the compiler
# writes the entry into each kernel). With it, the walker gives the
# keywords of a call to the kernel (src/host.c), and the fill leaves such
# a method to its row (src/walk.c). The flag is in BASE_CFLAGS, so the
# host build and the build kit have it. Read off the source of the compiler.
FX_EXT_KW := $(if $(shell grep -l sp_ext_send_kw $(SPINEL)/src/codegen.c 2>/dev/null),-DFX_EXT_KW)
# A spinel whose --ext-class tells the members of a Struct and a Data
# (sp_ext_record_of), which the walker reads for to_h, [], == and the
# others (src/struct.c). Read off the source of the compiler, as above.
FX_EXT_RECORD := $(if $(shell grep -l sp_ext_record_of $(SPINEL)/src/codegen.c 2>/dev/null),-DFX_EXT_RECORD)
HOST_CFLAGS = $(BASE_CFLAGS) -DSP_INT_OVERFLOW_MODE_$(HOST_INT_OVERFLOW)
# macOS: crypt(3) is in libSystem, with no libcrypt to name, and Homebrew
# keeps libffi and OpenSSL out of the default paths (keg-only). Their
# directories go through CPATH and LIBRARY_PATH, as spinel's own Makefile
# passes them, so that the compile, the link and the probe of
# tools/bop_report.rb see them alike. Set only on a host that has them, so
# another host's environment is untouched. The tools of the build take the
# host from RUBY_PLATFORM (tools/bop_report.rb, tools/native_link.rb).
HOST_OS := $(shell uname -s)
ifeq ($(HOST_OS),Darwin)
CRYPT_LIBS =
empty :=
space := $(empty) $(empty)
BREW_PREFIXES := $(sort $(wildcard $(foreach f,libffi openssl@3 openssl,$(shell brew --prefix $(f) 2>/dev/null))))
ifneq ($(BREW_PREFIXES),)
export CPATH := $(subst $(space),:,$(addsuffix /include,$(BREW_PREFIXES)))$(if $(CPATH),:$(CPATH))
export LIBRARY_PATH := $(subst $(space),:,$(addsuffix /lib,$(BREW_PREFIXES)))$(if $(LIBRARY_PATH),:$(LIBRARY_PATH))
# `xpin build` runs the compiler with the same two (kit.conf)
KIT_CPATH = $(CPATH)
KIT_LIBRARY_PATH = $(LIBRARY_PATH)
endif
else
CRYPT_LIBS = -lcrypt
endif
# Windows: the shim of spinel (lib/win32) gives the POSIX headers, and the
# flags and libraries are those of spinel's win32.mk; -L names its empty
# archives of -lc, -ldl and -lcrypt. The dlsym of the shim finds a function
# of the binary in its exports, which -rdynamic does not make there.
ifeq ($(OS),Windows_NT)
CC = gcc
RT_CFLAGS += -I$(SPINEL)/lib/win32 -D_FILE_OFFSET_BITS=64 -DWIN32_LEAN_AND_MEAN \
             -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -mcmodel=small
RT_LIBS += -static -L$(SPINEL)/lib/win32 -lwinpthread -lws2_32 -lbcrypt -lcrypt32 -Wl,--stack,8388608
ifeq ($(FFI),1)
FFI_LIBS = -lffi -ldl -Wl,--export-all-symbols
endif
endif
# The prism of the binary: the whole library, made here from the source
# that spinel fetches (vendor/prism). The libprism.a of spinel leaves the
# serialization API out, which spinel does not call. The prism gem of
# --irb calls it through FFI (pm_serialize_parse and others).
PRISM_DIR = $(SPINEL)/vendor/prism
PRISM_LIB = $(BUILD)/libprism.a
LIBS = $(RT_ARCHIVE) $(PRISM_LIB) -lm $(CRYPT_LIBS) $(RT_LIBS) $(FFI_LIBS)

# LINK_STATIC=DIR links the libraries of DIR that the binary would load as
# shared ones -- libffi.a, libssl.a, libcrypto.a, libcrypt.a, whichever DIR
# has -- into the binary instead: a fluxpinel that starts on a machine with
# none of them (a prebuilt one, copied to other systems). Each -lNAME of the
# link becomes DIR/libNAME.a, so a shared library beside it or in a system
# directory is never picked. On an ELF host their symbols stay out of the
# binary's dynamic symbols (--exclude-libs): a library that a program opens
# with ffi_lib binds to its own copy, not to the binary's. An ffi_lib of one
# of them that the system does not have is not an error (FX_LINKED_LIBS in
# src/ffi.c): the package's native functions are in the binary. The kit
# (kit.conf, native.flags) keeps the -l flags, for `xpin build` on the
# machine that has the libraries.
LINK_STATIC ?=
FX_STATIC_NAMES := $(strip $(if $(LINK_STATIC),$(foreach l,ffi ssl crypto crypt,$(if $(wildcard $(LINK_STATIC)/lib$(l).a),$(l)))))
fx_static = $(foreach w,$(1),$(if $(filter $(addprefix -l,$(FX_STATIC_NAMES)),$(w)),$(LINK_STATIC)/lib$(patsubst -l%,%,$(w)).a,$(w)))
fx_comma := ,
fx_empty :=
fx_space := $(fx_empty) $(fx_empty)
ifneq ($(FX_STATIC_NAMES),)
FX_STATIC_CFLAGS = -DFX_LINKED_LIBS='" $(FX_STATIC_NAMES) "'
# native.flags is read when the recipe runs: sed puts the archives in its -l
# flags (the line padded with a space, so each flag has one on both sides)
FX_STATIC_SED = sed -e 's/$$/ /' $(foreach l,$(FX_STATIC_NAMES),-e 's| -l$(l) | $(LINK_STATIC)/lib$(l).a |g')
ifneq ($(HOST_OS),Darwin)
FX_STATIC_LDFLAGS = -Wl,--exclude-libs,$(subst $(fx_space),:,$(patsubst %,lib%.a,$(FX_STATIC_NAMES)))
endif
FX_LINK_LIBS = $(call fx_static,$(LIBS)) $(if $(filter Linux,$(HOST_OS)),-ldl -lpthread)
else
FX_STATIC_CFLAGS =
FX_STATIC_SED = cat
FX_STATIC_LDFLAGS =
FX_LINK_LIBS = $(LIBS)
# Windows links with -static (RT_LIBS): the libraries are in the binary,
# with no libNAME.so to open
ifeq ($(OS),Windows_NT)
FX_STATIC_CFLAGS = -DFX_LINKED_LIBS='" ffi ssl crypto crypt "'
endif
endif

# The other names of the command (src/xpin.c): links to the binary.
NAMES = $(BUILD)/ruby $(BUILD)/irb $(BUILD)/xpin

all: $(BUILD)/fluxpinel $(NAMES) $(BUILD)/kit.conf

# kit.conf: a line `name=value` for each thing that `xpin build` reads
# (lib/fluxpinel/xpin/kit.rb). cflags and libs are the flags of a host
# build, with the paths of the kit. They go to the recipe through the
# environment, because they have quotes. The file changes only when a
# value changes.
#
# XPIN_INT_OVERFLOW is the integer overflow mode of a binary of
# `xpin build`, for the interpreter and the native part. PROMOTE is the
# mode of the interpreter alone (INT_OVERFLOW), so a program gives the
# same Integer with and with no native part.
XPIN_INT_OVERFLOW ?= PROMOTE
KIT_OVERFLOW = $(shell echo $(XPIN_INT_OVERFLOW) | tr A-Z a-z)
# $(call to_kit,TEXT) is TEXT with each path of the spinel checkout as the
# path of the kit, and KIT_SED is the same change for sed. When the
# directory of Fluxpinel is in the spinel checkout, its paths start with
# the path of spinel: FX_DIR_MARK stands for them during the change. In a
# source archive the spinel checkout is in the directory of Fluxpinel, and
# the change needs no mark.
ifneq ($(filter $(SPINEL)/%,$(CURDIR)),)
FX_DIR_MARK = @FLUXPINEL_DIR@/
to_kit = $(subst $(FX_DIR_MARK),$(CURDIR)/,$(subst $(SPINEL)/,$(KIT_SPINEL)/,$(subst $(CURDIR)/,$(FX_DIR_MARK),$(1))))
KIT_SED = -e 's|$(CURDIR)/|$(FX_DIR_MARK)|g' -e 's|$(SPINEL)/|$(KIT_SPINEL)/|g' -e 's|$(FX_DIR_MARK)|$(CURDIR)/|g'
else
to_kit = $(subst $(SPINEL)/,$(KIT_SPINEL)/,$(1))
KIT_SED = -e 's|$(SPINEL)/|$(KIT_SPINEL)/|g'
endif
export FX_KIT_CFLAGS = $(subst -Isrc ,-I$(KIT)/src ,$(subst -I$(BUILD) ,-I$(KIT_GEN) ,$(call to_kit,$(BASE_CFLAGS)))) \
  -DSP_INT_OVERFLOW_MODE_$(XPIN_INT_OVERFLOW)
export FX_KIT_LIBS = $(subst $(PRISM_LIB),$(KIT_GEN)/libprism.a,$(call to_kit,$(LIBS)))
$(BUILD)/kit.conf: FORCE
	@mkdir -p $(BUILD)
	@t=$@.$$$$.tmp; { printf 'stamp=%s\n' '$(FX_VERSION) $(FX_SPINEL_REV)'; \
	   printf 'cc=%s\n' '$(CC)'; \
	   printf 'cflags=%s\n' "$$FX_KIT_CFLAGS"; \
	   printf 'libs=%s\n' "$$FX_KIT_LIBS"; \
	   printf 'off_flags=%s\n' '$(KIT_GEN)/off.flags'; \
	   printf 'native_flags=%s\n' '$(if $(NATIVE_FLAGS),$(KIT_GEN)/native.flags)'; \
	   printf 'spinel=%s\n' '$(KIT_SPINEL)/bin/spinel'; \
	   printf 'spin=%s\n' '$(KIT_SPINEL)/bin/spin'; \
	   printf 'src=%s\n' '$(KIT)/src'; \
	   printf 'tools=%s\n' '$(KIT)/tools'; \
	   printf 'kernel=%s\n' '$(KIT)/kernel'; \
	   printf 'packages=%s\n' '$(KIT_PACKAGES)'; \
	   printf 'builtins=%s\n' '$(KIT_BUILTINS)'; \
	   printf 'lib=%s\n' '$(KIT_LIB)'; \
	   printf 'irb_libs=%s\n' '$(KIT_IRB_LIBS)'; \
	   printf 'overflow=%s\n' '$(KIT_OVERFLOW)'; \
	   printf 'cpath=%s\n' '$(KIT_CPATH)'; \
	   printf 'library_path=%s\n' '$(KIT_LIBRARY_PATH)'; } > $$t \
	  && { cmp -s $$t $@ && rm -f $$t || mv -f $$t $@; } \
	  || { rm -f $$t; exit 1; }

# Create kit.conf only when missing so test/oracle targets run after
# `make CC=...` preserve the existing build's compiler settings.
.PHONY: ensure-kit
ensure-kit:
	@if [ ! -f $(BUILD)/kit.conf ]; then $(MAKE) --no-print-directory $(BUILD)/kit.conf; fi

$(NAMES): $(BUILD)/fluxpinel
	ln -sf fluxpinel $@

# The generator includes the table and the traits of the spinel source, so
# a change there regenerates the wrappers.
SPINEL_TABLES = $(SPINEL)/src/builtin_ops.c $(SPINEL)/src/builtin_ops.h $(SPINEL)/src/types.c \
                $(SPINEL)/src/types.h $(SPINEL)/src/sp_xalloc.c $(SPINEL)/src/sp_xalloc.h \
                $(wildcard $(SPINEL)/src/*.inc)

# A source archive builds its spinel first, with a make of its own: the
# variables of this make (BUILD, PREFIX) are not the ones of spinel.
SPINEL_JOBS ?= $(shell getconf _NPROCESSORS_ONLN 2>/dev/null || echo 1)
ifneq ($(SPINEL_BUILT),)
$(SPINEL_BUILT):
	MAKEFLAGS= $(MAKE) -C $(SPINEL) -j$(SPINEL_JOBS)
	touch $@
endif

# The file changes only when the name of the source of spinel changes.
SPINEL_ID = $(BUILD)/spinel.id
$(SPINEL_ID): FORCE
	@mkdir -p $(BUILD)
	@echo '$(SPINEL_ID_NOW)' | cmp -s - $@ || echo '$(SPINEL_ID_NOW)' > $@

$(BUILD)/bop_gen: tools/bop_gen.c tools/bop_gen_decls.h $(SPINEL_TABLES) $(SPINEL_ID) | $(SPINEL_BUILT)
	mkdir -p $(BUILD)
	$(CC) -std=gnu11 -include stdarg.h -include builtin_names.h -include tools/bop_gen_decls.h \
	  -I$(SPINEL)/src -o $@ $< \
	  $(SPINEL)/src/types.c $(SPINEL)/src/sp_xalloc.c $(SPINEL)/src/builtin_names.c

$(BUILD)/bop_gen_out.c: $(BUILD)/bop_gen
	$(BUILD)/bop_gen $@ $(BUILD)/manifest.tsv

# The first stage of a bootstrap build: the RUBY of the second stage.
$(STAGE1)/fluxpinel: | $(SPINEL_BUILT)
	$(MAKE) BUILD=$(STAGE1) BOOTSTRAP=stage1 FFI=0 EMBED=0 PREFIX= GEM_DIRS_FIRST= $(STAGE1)/fluxpinel

# off.flags turns off each wrapper that does not compile or link. The
# first stage takes the list of PREGEN.
ifeq ($(BOOTSTRAP),stage1)
$(BUILD)/off.flags: $(PREGEN)/off.flags
	mkdir -p $(BUILD)
	cp $< $@
else
$(BUILD)/off.flags: $(BUILD)/bop_gen_out.c tools/bop_report.rb | $(RUBY_DEP)
	SPINEL=$(SPINEL) RT_ARCHIVE=$(RT_ARCHIVE) RT_CFLAGS="$(RT_CFLAGS)" RT_LIBS="$(RT_LIBS)" \
	  $(RUBY) tools/bop_report.rb $(BUILD) > $(BUILD)/bop_report.txt
endif

# gem_dirs.h names the lib directories of the libraries of --irb, which
# make libs puts in IRB_LIBS_DIR. The header changes only when the
# directories change. GEM_DIRS_FIRST names directories that come before
# them (a checkout of Reline). A build with PREFIX names the copies that
# make install puts in FX_HOME/libs.
IRB_GEMS = irb reline prism rdoc did_you_mean
IRB_LIBS_DIR ?= $(CURDIR)/deps/libs
GEM_DIRS_FIRST ?=
ifeq ($(BOOTSTRAP),stage1)
# the first stage has no library of --irb
$(BUILD)/gem_dirs.h:
	@mkdir -p $(BUILD)
	@echo '/* the first stage: no library of --irb */' > $@
else
$(BUILD)/gem_dirs.h: tools/gem_dirs.rb FORCE | $(RUBY_DEP)
	@mkdir -p $(BUILD)
	@GEM_DIRS_FIRST="$(GEM_DIRS_FIRST)" GEM_DIRS_AS="$(if $(PREFIX),$(FX_HOME)/libs)" \
	  $(RUBY) tools/gem_dirs.rb $(IRB_LIBS_DIR) $(IRB_GEMS) > $@.tmp && { cmp -s $@.tmp $@ && rm $@.tmp || mv $@.tmp $@; }
endif

# spinel.rev records the spinel commit that the binary was built from. The
# oracle compares it with the spinel tree it tests.
$(BUILD)/native.flags: tools/native_link.rb $(wildcard $(SPINEL)/packages/*/*.rb) $(BUILD)/spinel_path | $(RUBY_DEP)
	mkdir -p $(BUILD)
	$(RUBY) tools/native_link.rb $(SPINEL) $(THREADS) $(FFI) > $@

# prelude.inc: the builtin methods with a block that src/prelude.rb writes
# in Ruby. responds.inc: the public methods of the builtin classes of
# CRuby, for respond_to? (src/responds.c); with no gems, so that the
# methods of RubyGems stay out. A bootstrap build takes the two from
# PREGEN: only a CRuby makes responds.inc, and prelude.inc is the same on
# each machine.
ifeq ($(BOOTSTRAP),0)
$(BUILD)/prelude.inc: src/prelude.rb tools/prelude_gen.rb
	mkdir -p $(BUILD)
	$(RUBY) tools/prelude_gen.rb src/prelude.rb > $@

$(BUILD)/responds.inc: tools/responds_gen.rb $(SPINEL)/lib/sp_builtin_classes.h src/fx_tu.c
	mkdir -p $(BUILD)
	$(RUBY) --disable-gems tools/responds_gen.rb $(SPINEL)/lib/sp_builtin_classes.h src/fx_tu.c > $@
else
$(BUILD)/prelude.inc: $(PREGEN)/prelude.inc
	mkdir -p $(BUILD)
	cp $< $@

$(BUILD)/responds.inc: $(PREGEN)/responds.inc
	mkdir -p $(BUILD)
	cp $< $@
endif

# make pregen: the files of PREGEN, from this build and this CRuby, for a
# bootstrap build (the source archive carries them).
pregen: $(BUILD)/fluxpinel
	mkdir -p $(PREGEN)
	cp $(BUILD)/prelude.inc $(BUILD)/responds.inc $(BUILD)/off.flags $(PREGEN)/
	ruby tools/engine_flags.rb $(SPINEL) > $(PREGEN)/engine.flags

# A bootstrap build in BOOT_BUILD, with a ruby on PATH that fails when a
# rule calls it (test/noruby). The files that the first stage makes are
# the ones of the build with CRuby, and the binary passes the cases of the
# command line.
BOOT_BUILD = $(BUILD)/boot
test-bootstrap: pregen
	PATH="$(CURDIR)/test/noruby:$$PATH" $(MAKE) BOOTSTRAP=1 BUILD=$(BOOT_BUILD) all
	cmp $(BOOT_BUILD)/off.flags $(BUILD)/off.flags
	cmp $(BOOT_BUILD)/native.flags $(BUILD)/native.flags
	cmp $(BOOT_BUILD)/gem_dirs.h $(BUILD)/gem_dirs.h
	ruby test/cli.rb $(BOOT_BUILD)/fluxpinel

# int_overflow records the mode of the binary. It changes only when the
# mode changes, and the binary is then made again. The oracle reads it.
$(BUILD)/int_overflow: FORCE
	@mkdir -p $(BUILD)
	@echo '$(INT_OVERFLOW)' | cmp -s - $@ || echo '$(INT_OVERFLOW)' > $@

EMBED_MODE = $(EMBED) $(EMBED_EXTRA)
$(BUILD)/embed_mode: FORCE
	@mkdir -p $(BUILD)
	@echo '$(EMBED_MODE)' | cmp -s - $@ || echo '$(EMBED_MODE)' > $@

# prefix_mode records the PREFIX of the binary, as int_overflow does the
# mode.
$(BUILD)/prefix_mode: FORCE
	@mkdir -p $(BUILD)
	@echo '$(PREFIX)' | cmp -s - $@ || echo '$(PREFIX)' > $@

# spinel_path records the checkout of spinel the build reads (SPINEL): the
# binary has its packages' paths in it, and native.flags its objects', so a
# build from another checkout of the same source makes both again.
SPINEL_PATH = $(abspath $(SPINEL))
$(BUILD)/spinel_path: FORCE
	@mkdir -p $(BUILD)
	@echo '$(SPINEL_PATH)' | cmp -s - $@ || echo '$(SPINEL_PATH)' > $@

# static_mode records what LINK_STATIC links in (its directory and the
# archives found there), as prefix_mode does PREFIX: a build with another
# LINK_STATIC, or none, links the binary again, and so does a changed
# archive, which the binary also depends on.
STATIC_MODE = $(if $(FX_STATIC_NAMES),$(abspath $(LINK_STATIC)) $(FX_STATIC_NAMES))
FX_STATIC_ARCHIVES = $(foreach l,$(FX_STATIC_NAMES),$(LINK_STATIC)/lib$(l).a)
$(BUILD)/static_mode: FORCE
	@mkdir -p $(BUILD)
	@echo '$(STATIC_MODE)' | cmp -s - $@ || echo '$(STATIC_MODE)' > $@

# the Ruby files of the libraries, and of EMBED_EXTRA, as a table of C,
# for EMBED=1. embed.args makes the table again for a new EMBED_EXTRA.
EMBED_EXTRA_DIRS = $(foreach pair,$(EMBED_EXTRA),$(word 2,$(subst =, ,$(pair))))
EMBED_SOURCES = $(shell find $(SPINEL)/packages $(SPINEL)/builtins lib -name '*.rb' -not -path '*/test/*' 2>/dev/null) \
                $(if $(EMBED_EXTRA_DIRS),$(shell find $(EMBED_EXTRA_DIRS) -name '*.rb' 2>/dev/null))
$(BUILD)/embed.args: FORCE
	@mkdir -p $(BUILD)
	@echo '$(EMBED_EXTRA)' | cmp -s - $@ || echo '$(EMBED_EXTRA)' > $@

$(BUILD)/embed.inc: tools/embed_gen.rb $(EMBED_SOURCES) $(SPINEL_ID) $(BUILD)/embed.args
	@mkdir -p $(BUILD)
	$(RUBY) tools/embed_gen.rb $(EMBED_DIRS) $(if $(EMBED_EXTRA),--extra $(EMBED_EXTRA)) > $@.tmp && mv $@.tmp $@

# Each source file of prism compiles to an object of its own name; the
# names of src and src/util do not repeat.
$(PRISM_LIB): $(SPINEL_ID) $(wildcard $(PRISM_DIR)/src/*.c $(PRISM_DIR)/src/util/*.c $(PRISM_DIR)/include/prism/*.h)
	rm -rf $(BUILD)/prism $@
	mkdir -p $(BUILD)/prism
	for f in $(PRISM_DIR)/src/*.c $(PRISM_DIR)/src/util/*.c; do \
	  $(CC) -c -O2 -I$(PRISM_DIR)/include -I$(PRISM_DIR)/src -o $(BUILD)/prism/$$(basename $$f .c).o $$f || exit 1; \
	done
	$(AR) rcs $@ $(BUILD)/prism/*.o

$(BUILD)/fluxpinel: src/*.c src/*.h $(BUILD)/bop_gen_out.c $(BUILD)/off.flags $(BUILD)/prelude.inc $(BUILD)/responds.inc \
                    $(BUILD)/gem_dirs.h $(NATIVE_FLAGS) VERSION $(BUILD)/int_overflow $(BUILD)/embed_mode $(EMBED_INC) \
                    $(BUILD)/prefix_mode $(BUILD)/spinel_path $(BUILD)/static_mode $(FX_STATIC_ARCHIVES) $(PRISM_LIB)
	$(CC) $(CFLAGS) $(FX_STATIC_CFLAGS) $$(cat $(BUILD)/off.flags) -o $@ src/main.c \
	  $(if $(NATIVE_FLAGS),$$($(FX_STATIC_SED) $(NATIVE_FLAGS))) $(FX_LINK_LIBS) $(FX_STATIC_LDFLAGS)
	$(if $(DIST_MARK),cp .fluxpinel-dist,git -C $(SPINEL) rev-parse HEAD >) $(BUILD)/spinel.rev

# A missing GC root passes the plain run and fails the stress run: the
# collector runs at each allocation, and the verify mode aborts on a freed
# object that is still referenced.
TEST_DIRS = test/m2 test/m3

test: $(BUILD)/fluxpinel $(NAMES) ensure-kit park-audit guideline-audit
	ruby test/run.rb $(BUILD)/fluxpinel $(TEST_DIRS)
	SPINEL_GC_STRESS=2 SPINEL_GC_VERIFY=1 ruby test/run.rb $(BUILD)/fluxpinel $(TEST_DIRS)
	ruby test/console.rb $(BUILD)/fluxpinel test/console
	SPINEL_GC_STRESS=2 SPINEL_GC_VERIFY=1 ruby test/console.rb $(BUILD)/fluxpinel test/console
	ruby test/cli.rb $(BUILD)/fluxpinel
	$(if $(FX_RELOCATABLE_BUILD),ruby test/relocate.rb $(BUILD)/fluxpinel $(SPINEL))
	ruby test/spinel_run.rb $(SPINEL)/bin/spinel $(BUILD)/fluxpinel
	ruby test/irb.rb $(BUILD)/fluxpinel test/irb $(IRB_LIBS_DIR)
	ruby test/ripper.rb $(BUILD)/fluxpinel test/ripper
	ruby test/irb_tty.rb $(BUILD)/fluxpinel
	SPINEL_GC_STRESS=2 SPINEL_GC_VERIFY=1 ruby test/irb_tty.rb $(BUILD)/fluxpinel

# Every call of a runtime function that parks the green thread gives up the
# walker lock (FX_UNLOCKED). The audit reads the runtime for the functions
# that park, so a change of spinel that adds one fails here.
park-audit: $(BUILD)/bop_gen_out.c
	ruby tools/park_audit.rb $(SPINEL) src/*.c $(BUILD)/bop_gen_out.c

# The rules of docs/guidelines that a script can check: a file of lib/ in
# place of a file of a package, and a hook that does not save the function
# of the compiled program. The audit reads the sources only. A finding that
# tools/guideline_known.txt does not name fails here.
guideline-audit:
	ruby tools/guideline_audit.rb $(SPINEL)

# The host build (docs/design.md, section 3.6): a kernel, a program that
# spinel emits as a library, and Fluxpinel in one TU. The runtime keeps its
# exception stack and other state static in each TU, so the walker and the
# kernel must share the TU to share that state. KERNEL names the program
# and KERNEL_ENTRIES the methods that it exports as entries. The list here
# is for the kernel of the tests. Another kernel has no entry unless
# KERNEL_ENTRIES names some.
KERNEL ?= test/kernel/app.rb
ifeq ($(KERNEL),test/kernel/app.rb)
KERNEL_ENTRIES ?= FxKernel.ping,FxKernel.add,FxKernel.make,FxKernel.bump,FxKernel.boom,FxKernel.pair,$\
                  FxKernel.greet_all,FxKernel.script,FxKernel.rescue_script,FxKernel.console,$\
                  FxKernel.shape,FxKernel.grow,FxKernel.len,FxKernel.describe,FxKernel.sessions
endif
HOST = $(BUILD)/host
# The binary is $(HOST)/$(HOST_NAME). With KERNEL_MAIN (an entry such as
# App.main), it takes no script and calls that entry with ARGV.
HOST_NAME = fluxpinel
KERNEL_MAIN =
# With KERNEL_PROGRAM=1, the kernel is the whole program: the binary takes no
# script and calls no entry, and the top level of the kernel runs with ARGV.
KERNEL_PROGRAM =
KERNEL_OVERFLOW = $(shell echo $(HOST_INT_OVERFLOW) | tr A-Z a-z)
# KERNEL_FLAGS: more flags of spinel for the kernel, such as the ones that
# `spin flags` prints for a spin project (-I DIR --rbs DIR). HOST_LIBS: more
# objects and libraries for the link, such as the objects of a package of
# the spin project. The libraries that the kernel binds with ffi_lib
# (-lsqlite3) need no entry: the link reads them from the kernel C.
KERNEL_FLAGS =
HOST_LIBS =
# The classes whose methods the kernel exports by name (host.c reads the
# table through sp_ext_methods): all of them.
KERNEL_EXT_CLASS = all

# The variables of each step go in a file that changes only when a value
# changes, so a new value makes the step again: kernel.args for the
# kernel C, link.args for the link.
KERNEL_ARGS = $(KERNEL) $(KERNEL_ENTRIES) $(KERNEL_FLAGS) $(KERNEL_OVERFLOW) $(KERNEL_EXT_CLASS)
LINK_ARGS = $(KERNEL_MAIN) $(KERNEL_PROGRAM) $(HOST_LIBS)

$(HOST)/kernel.args: FORCE
	@mkdir -p $(HOST)
	@echo '$(KERNEL_ARGS)' | cmp -s - $@ || echo '$(KERNEL_ARGS)' > $@

$(HOST)/link.args: FORCE
	@mkdir -p $(HOST)
	@echo '$(LINK_ARGS)' | cmp -s - $@ || echo '$(LINK_ARGS)' > $@

$(HOST)/embed_mode: FORCE
	@mkdir -p $(HOST)
	@echo '$(EMBED_MODE)' | cmp -s - $@ || echo '$(EMBED_MODE)' > $@

# kernel.d names each source file of the kernel, so a change of a file that
# KERNEL requires makes the kernel C again. The #line directives of the
# kernel C name the files. A name with no file (a source of a Roundhouse
# view, for example) does not go in. Each file is also a target with no
# rule, so a removed file does not stop make.
-include $(HOST)/kernel.d

$(HOST)/kernel.c: $(KERNEL) kernel/fluxpinel.rb src/kernel_prelude.h $(SPINEL_ID) $(HOST)/kernel.args
	mkdir -p $(HOST)
	$(SPINEL)/spinel $(KERNEL) -c -o $@ --force --int-overflow $(KERNEL_OVERFLOW) $(KERNEL_FLAGS) \
	  --ext-init fx_kernel_init $(if $(KERNEL_ENTRIES),--ext-entry $(KERNEL_ENTRIES)) \
	  --ext-class $(KERNEL_EXT_CLASS)
	# the defines of the kernel before spinel_rt.h, for kernel_prelude.h
	sed '/^#include "spinel_rt.h"/q' $@ | grep '^#define' > $(HOST)/kernel_defines.h || { rm -f $@; exit 1; }
	{ grep -o '^#line [0-9]* "[^"<]*"' $@ || true; } | cut -d'"' -f2 | sort -u | \
	  while read f; do if test -f "$$f"; then echo "$$f"; fi; done > $(HOST)/kernel.srcs
	{ printf '$@:'; tr '\n' ' ' < $(HOST)/kernel.srcs; echo; sed 's/$$/:/' $(HOST)/kernel.srcs; } > $(HOST)/kernel.d

# the libraries that the kernel binds (ffi_lib): spinel names each one in a
# comment of the kernel C, for the link
$(HOST)/kernel.libs: $(HOST)/kernel.c
	sed -n 's|^/\* SPINEL_LINK: \(.*\) \*/$$|\1|p' $< | sort -u | tr '\n' ' ' > $@

# the wrapper of each entry (host.c)
$(HOST)/entries.c: $(HOST)/kernel.c tools/entry_gen.rb tools/c_box.rb
	$(RUBY) tools/entry_gen.rb '$(KERNEL_ENTRIES)' $(HOST)/kernel.h > $@

# the box of each kind of ivar of the kernel (src/object.c)
$(HOST)/ivars.c: $(HOST)/kernel.c tools/ivar_gen.rb tools/c_box.rb
	$(RUBY) tools/ivar_gen.rb $(HOST)/kernel.c > $@

$(HOST)/$(HOST_NAME): src/*.c src/*.h $(HOST)/kernel.c $(HOST)/entries.c $(HOST)/ivars.c $(BUILD)/bop_gen_out.c \
              $(BUILD)/off.flags $(BUILD)/prelude.inc $(BUILD)/responds.inc $(BUILD)/gem_dirs.h $(NATIVE_FLAGS) \
              $(HOST)/link.args $(HOST)/kernel.libs $(HOST)/embed_mode $(EMBED_INC) $(PRISM_LIB)
	$(CC) $(HOST_CFLAGS) -I$(HOST) -DFX_KERNEL=fx_kernel_init $(if $(KERNEL_MAIN),'-DFX_KERNEL_MAIN="$(KERNEL_MAIN)"') \
	  $(if $(KERNEL_PROGRAM),'-DFX_KERNEL_MAIN=""' -DFX_KERNEL_PROGRAM) \
	  -include src/kernel_prelude.h -include $(HOST)/kernel.c \
	  -include $(HOST)/entries.c -include $(HOST)/ivars.c $$(cat $(BUILD)/off.flags) -o $@ src/main.c \
	  $(if $(NATIVE_FLAGS),$$(cat $(NATIVE_FLAGS))) $(LIBS) $(HOST_LIBS) $$(cat $(HOST)/kernel.libs)

host: $(HOST)/$(HOST_NAME)

HOST_REQUIRES = --require kernel/fluxpinel_cruby.rb --require $(KERNEL)

test-host: $(HOST)/fluxpinel ensure-kit
	ruby test/run.rb $(HOST_REQUIRES) --refused test/host_refused.txt $(HOST)/fluxpinel $(TEST_DIRS) test/host
	SPINEL_GC_STRESS=2 SPINEL_GC_VERIFY=1 ruby test/run.rb $(HOST_REQUIRES) --refused test/host_refused.txt $(HOST)/fluxpinel $(TEST_DIRS) test/host
	# a kernel with no entry
	$(MAKE) host HOST=$(BUILD)/host_bare KERNEL=test/kernel/bare.rb
	ruby test/run.rb --require kernel/fluxpinel_cruby.rb --require test/kernel/bare.rb \
	  $(BUILD)/host_bare/fluxpinel test/host_bare
	# a kernel that is the whole program
	$(MAKE) host HOST=$(BUILD)/host_program KERNEL=test/kernel/program.rb KERNEL_PROGRAM=1
	ruby test/program.rb $(BUILD)/host_program/fluxpinel test/kernel/program.rb

# The tests on a build with the libraries in the binary (EMBED=1), in a
# build directory of its own. The paths of the libraries in that binary
# name no file, so a test that requires a library passes only when the
# binary reads the library from itself.
# The build also holds the files of test/embed/app as a program does
# (EMBED_EXTRA), for test/embed.
test-embed:
	$(MAKE) BUILD=$(BUILD)/embed EMBED=1 EMBED_EXTRA=app=test/embed/app all
	ruby test/run.rb $(BUILD)/embed/fluxpinel $(TEST_DIRS) test/embed

# One session of IRB under valgrind. A String function of the runtime reads
# the byte ahead of its argument, so memory of libc given to one is a read
# outside a block: glibc has a 0 there and the tests pass, and the
# allocator of macOS has any byte there. IRB requires some hundreds of
# files and so reaches most of the loader. valgrind fails the target on
# its first report. Uninitialised values are not reported: the collector
# scans the stacks.
VALGRIND_SESSION ?= test/irb/eval.txt
VALGRIND_HOME = $(BUILD)/valgrind_home
test-valgrind: $(BUILD)/fluxpinel
	rm -rf $(VALGRIND_HOME)
	mkdir -p $(VALGRIND_HOME)
	HOME=$(CURDIR)/$(VALGRIND_HOME) XDG_CONFIG_HOME=$(CURDIR)/$(VALGRIND_HOME) NO_COLOR=1 \
	  valgrind -q --undef-value-errors=no --error-exitcode=99 $(BUILD)/fluxpinel --irb \
	  -f --nocolorize --nomultiline --nosingleline --simple-prompt < $(VALGRIND_SESSION) > /dev/null

# The oracle: the spinel test corpus under CRuby (.expected), Fluxpinel and AOT,
# in promote mode on both sides. In raise mode, spinel's analysis still
# promotes an Integer where it sees growth (10 ** 30), and a walker with no
# analysis cannot make the same choice. The oracle stops when Fluxpinel is
# built in another mode (INT_OVERFLOW).
# ORACLE_TIMEOUT is the seconds a test may run: the timeout is for a test
# that never ends, and the GC tests of spinel that measure a collector
# (gc_locality_build, gc_str_major_interval) take 5 to 7 seconds alone.
ORACLE_TIMEOUT = 30
oracle: $(BUILD)/fluxpinel ensure-kit
	ruby tools/oracle.rb --spinel $(SPINEL) --fluxpinel $(BUILD)/fluxpinel --timeout $(ORACLE_TIMEOUT) \
	  --int-overflow promote --out $(BUILD)/oracle

# The agree list (tools/oracle_agree.txt): the spinel test corpus under
# Fluxpinel only, and the names of the tests that give the CRuby answer
# (.expected). Spinel compiles nothing here, so the run takes about a
# minute. make regress runs last, on the new list: the census reads the
# tests that the list gained.
agree: $(BUILD)/fluxpinel ensure-kit
	ruby tools/oracle.rb --spinel $(SPINEL) --fluxpinel $(BUILD)/fluxpinel --timeout $(ORACLE_TIMEOUT) \
	  --int-overflow promote --out $(BUILD)/agree --agree tools/oracle_agree.txt
	ruby tools/reject.rb --spinel $(SPINEL) --fluxpinel $(BUILD)/fluxpinel --timeout $(ORACLE_TIMEOUT) \
	  --out $(BUILD)/agree-reject --agree tools/reject_agree.txt
	$(MAKE) regress

# The tests of the agree list, under Fluxpinel only. It finds in seconds a
# change of spinel that breaks Fluxpinel. The programs that spinel refuses
# (test/reject of spinel) have a list of their own, tools/reject_agree.txt:
# the refusals that the interpreter covers. CRuby gives their answer in the
# run (tools/reject.rb).
regress: $(BUILD)/fluxpinel ensure-kit
	ruby tools/oracle.rb --spinel $(SPINEL) --fluxpinel $(BUILD)/fluxpinel --timeout $(ORACLE_TIMEOUT) \
	  --int-overflow promote --out $(BUILD)/regress --regress tools/oracle_agree.txt
	ruby tools/reject.rb --spinel $(SPINEL) --fluxpinel $(BUILD)/fluxpinel --timeout $(ORACLE_TIMEOUT) \
	  --out $(BUILD)/regress-reject --regress tools/reject_agree.txt
	ruby tools/builtin_census.rb $(BUILD)/manifest.tsv $(BUILD)/regress/shadowed.txt

# The choice of the build (xpin compile --select) on the programs that
# spinel refuses (test/reject of spinel). The command tells the form of the
# binary of each program, with no build. A program that spinel compiles
# with the interpreter for some places gets a build, and runs against
# CRuby. tools/select_agree.txt gets the names of those that give the
# CRuby answer: a new rule of the choice adds names. Each build takes the
# time of the C compiler, so the run is no part of make test.
# SELECT_JOBS sets the builds at one time.
SELECT_JOBS ?= $(SPINEL_JOBS)
select-agree: all
	ruby tools/select_agree.rb --spinel $(SPINEL) --xpin $(BUILD)/xpin --out $(BUILD)/select-agree \
	  --list tools/select_agree.txt --jobs $(SELECT_JOBS)

# The measures of the goal on whole programs (tools/measure_programs.tsv):
# the answer beside CRuby, the time and the memory of a run, and the
# seconds of the build. Each program runs under the interpreter alone, as
# `spinel run` does, and gets the build that sorts the places of the
# interpreter (xpin compile --select), the same build with the classes of
# its line (--ext-class), and the build with a declared native part when
# its spin.toml has one. The builds take minutes, so the run is no part of
# make test.
measure: all
	ruby tools/measure.rb --xpin $(BUILD)/xpin --fluxpinel $(BUILD)/fluxpinel \
	  --programs tools/measure_programs.tsv --out $(BUILD)/measure

# The counts of the builtin layer (docs/design.md, section 3.2.2): the
# methods written by hand against the generated wrappers, and the shadows
# the last make regress found. A hand-written method that a wrapper of the
# generated table answers too fails here, unless tools/shadowed_known.txt
# lists it as work to do. A wrapper that the build turned off
# ($(BUILD)/bop_off.tsv) fails here too, unless tools/bop_off_known.txt
# lists it.
census: $(BUILD)/bop_gen_out.c
	ruby tools/builtin_census.rb $(BUILD)/manifest.tsv $(BUILD)/regress/shadowed.txt

# Why Fluxpinel has, or does not have, the builtin method M: the rows of
# the builtin table of spinel with that name, the state of the wrapper of
# each row, and the hand-written methods. M is a name (b) or the method as
# an error or a trace names it (String#b/0).
why: $(BUILD)/off.flags
	@ruby tools/bop_why.rb $(BUILD) '$(M)'

# The gem oracle: the entry files of the packages of spinel and the files of
# the libraries of --irb (reline, irb, prism, rdoc, from IRB_LIBS_DIR),
# loaded under Fluxpinel. The report lists the first failure of each and
# groups them by reason: the next things to make work.
gem-oracle: $(BUILD)/fluxpinel ensure-kit
	ruby tools/gem_oracle.rb --spinel $(SPINEL) --fluxpinel $(BUILD)/fluxpinel --libs $(IRB_LIBS_DIR) \
	  --out $(BUILD)/gem_oracle

# optcarrot at the commit in OPTCARROT_COMMIT (the branch that spinel tests),
# under CRuby and Fluxpinel in promote mode. Both sides must give the same
# checksum. OPTCARROT_FRAMES sets the frames.
DEPS_OPTCARROT = $(CURDIR)/deps/optcarrot
OPTCARROT_URL ?= https://github.com/mame/optcarrot.git
OPTCARROT_COMMIT := $(shell cat OPTCARROT_COMMIT)
OPTCARROT_FRAMES ?= 180

optcarrot:
	if [ ! -d $(DEPS_OPTCARROT)/.git ]; then \
	  git init -q $(DEPS_OPTCARROT) && git -C $(DEPS_OPTCARROT) remote add origin $(OPTCARROT_URL); fi
	if [ "$$(git -C $(DEPS_OPTCARROT) rev-parse -q --verify HEAD)" != "$(OPTCARROT_COMMIT)" ]; then \
	  git -C $(DEPS_OPTCARROT) fetch -q --depth 1 origin $(OPTCARROT_COMMIT) && \
	  git -C $(DEPS_OPTCARROT) checkout -q --detach FETCH_HEAD; fi
	$(MAKE) $(BUILD)/fluxpinel
	ruby tools/optcarrot.rb --dir $(DEPS_OPTCARROT) --fluxpinel $(BUILD)/fluxpinel \
	  --frames $(OPTCARROT_FRAMES)

# The gems of the Gemfile into the Ruby that runs make: the tests need
# them, the build does not.
gems:
	bundle install

# The Ruby libraries of --irb into IRB_LIBS_DIR: irb, reline, rdoc and
# did_you_mean at the versions of IRB_LIBS, from rubygems.org, and the Ruby
# library of the prism of the spinel checkout (tools/fetch_libs.rb). A
# library that is there at its version stays. Run it after a change of
# IRB_LIBS, and after a change of the prism of spinel.
libs:
	ruby tools/fetch_libs.rb IRB_LIBS $(IRB_LIBS_DIR) $(SPINEL) patches/prism_ffi.patch

# make install PREFIX=dir: a build of its own for PREFIX (INSTALL_BUILD),
# then the files that the binary reads, under DESTDIR:
#
#   PREFIX/bin                           fluxpinel, and the links xpin, ruby, irb
#   PREFIX/lib/fluxpinel/lib             lib/ of Fluxpinel
#   PREFIX/lib/fluxpinel/libs            the libraries of --irb (IRB_LIBS_DIR)
#   PREFIX/lib/fluxpinel/spinel/packages, builtins
#                                        the libraries of spinel; a directory
#                                        named test stays out
#   PREFIX/lib/fluxpinel/kit             the build kit of `xpin build`:
#                                        kit.conf, src, tools, kernel, gen
#                                        (gen has libprism.a)
#   PREFIX/lib/fluxpinel/spinel/bin, lib, vendor, include
#                                        the build kit: the compiler and the
#                                        runtime of spinel
#
# The install does not need the checkout after that. make test-install
# installs into INSTALL_BUILD/prefix and checks the result.
INSTALL_BUILD = $(BUILD)/install
INSTALL_TO = $(DESTDIR)$(PREFIX)
INSTALL_HOME = $(DESTDIR)$(FX_HOME)
# The tools and the generated files of the build kit.
KIT_TOOLS = tools/entry_gen.rb tools/ivar_gen.rb tools/c_box.rb tools/embed_gen.rb
KIT_GEN_FILES = bop_gen_out.c off.flags prelude.inc responds.inc gem_dirs.h libprism.a
install:
	@test -n "$(PREFIX)" || { echo "make install: set PREFIX, the directory of the install" >&2; exit 1; }
	$(MAKE) BUILD=$(INSTALL_BUILD) PREFIX=$(PREFIX) all
	mkdir -p $(INSTALL_TO)/bin $(INSTALL_HOME)/spinel
	cp $(INSTALL_BUILD)/fluxpinel $(INSTALL_TO)/bin/fluxpinel
	for n in xpin ruby irb; do ln -sf fluxpinel $(INSTALL_TO)/bin/$$n; done
	rm -rf $(INSTALL_HOME)/lib $(INSTALL_HOME)/libs $(INSTALL_HOME)/spinel/packages $(INSTALL_HOME)/spinel/builtins
	cp -R lib $(INSTALL_HOME)/lib
	cp -R $(IRB_LIBS_DIR) $(INSTALL_HOME)/libs
	cd $(SPINEL) && find packages builtins -type f -not -path '*/test/*' | tar -cf - -T - | tar -xf - -C $(INSTALL_HOME)/spinel
	cp LICENSE $(INSTALL_HOME)/LICENSE
	cp $(SPINEL)/LICENSE $(INSTALL_HOME)/spinel/LICENSE
	# the build kit (KIT_CONF)
	rm -rf $(INSTALL_HOME)/kit $(INSTALL_HOME)/spinel/bin $(INSTALL_HOME)/spinel/lib $(INSTALL_HOME)/spinel/build \
	  $(INSTALL_HOME)/spinel/vendor $(INSTALL_HOME)/spinel/include
	mkdir -p $(INSTALL_HOME)/kit/src $(INSTALL_HOME)/kit/tools $(INSTALL_HOME)/kit/kernel $(INSTALL_HOME)/kit/gen \
	  $(INSTALL_HOME)/spinel/bin $(INSTALL_HOME)/spinel/vendor/prism
	cp src/*.c src/*.h $(INSTALL_HOME)/kit/src
	cp $(KIT_TOOLS) $(INSTALL_HOME)/kit/tools
	cp kernel/fluxpinel.rb $(INSTALL_HOME)/kit/kernel
	cp $(addprefix $(INSTALL_BUILD)/,$(KIT_GEN_FILES)) $(INSTALL_HOME)/kit/gen
	$(if $(NATIVE_FLAGS),sed $(KIT_SED) $(INSTALL_BUILD)/native.flags > $(INSTALL_HOME)/kit/gen/native.flags)
	cp $(INSTALL_BUILD)/kit.conf $(INSTALL_HOME)/kit/kit.conf
	cp $(SPINEL)/bin/spinel $(SPINEL)/bin/spin $(INSTALL_HOME)/spinel/bin
	cp -R $(SPINEL)/vendor/prism/include $(INSTALL_HOME)/spinel/vendor/prism/include
	cp -R $(SPINEL)/include $(INSTALL_HOME)/spinel/include
	cd $(SPINEL) && find lib -type f \( -name '*.h' -o -name '*.inc' \) \
	  -not -path 'lib/wasi/*' -not -path 'lib/win32/*' | tar -cf - -T - | tar -xf - -C $(INSTALL_HOME)/spinel
	# the archive of the interpreter, and the one that spinel links for a
	# program with no thread (xpin compile). spinel finds its lib
	# directory by the second one.
	cp $(sort $(RT_ARCHIVE) $(SPINEL)/lib/libspinel_rt.a) $(INSTALL_HOME)/spinel/lib

TEST_PREFIX = $(CURDIR)/$(INSTALL_BUILD)/prefix
test-install:
	$(MAKE) install PREFIX=$(TEST_PREFIX) GEM_DIRS_FIRST=
	ruby test/install.rb $(TEST_PREFIX) $(CURDIR) $(SPINEL)
	ruby test/xpin.rb $(TEST_PREFIX)/bin $(TEST_PREFIX) $(CURDIR) $(SPINEL)

# xpin build on the projects of test/xpin, with the build kit of the
# checkout: the binary of each project, and the failures.
test-xpin: all
	ruby test/xpin.rb $(BUILD)

# make dist: the source archive DIST_DIR/fluxpinel-VERSION.tar.gz. A
# machine with a C compiler, make and libffi builds it with
# `make install PREFIX=dir`: no git, no CRuby and no network. The archive
# has the layout of a checkout after make deps:
#
#   the tracked files of Fluxpinel
#   pregen/           make pregen
#   deps/spinel/      the source of spinel at its commit, with no test and no
#                     benchmark directory, with vendor/prism and vendor/rbs
#                     (the files that its make deps fetches) and the
#                     header that its make writes with ruby
#   deps/libs/        make libs
#   .fluxpinel-dist   the commit of spinel
#
# The spinel checkout must have no change outside the directory of
# Fluxpinel. The directory of Fluxpinel too: the archive
# takes the tracked files as the directory has them, so DIST_DIRTY=1 makes
# an archive of work that is not committed (make test-dist).
DIST_DIR = $(BUILD)/dist
DIST_NAME = fluxpinel-$(FX_VERSION)
DIST_TREE = $(DIST_DIR)/$(DIST_NAME)
DIST_DIRTY ?= 0
dist: pregen libs
	@test -z "$$(git -C $(SPINEL) status --porcelain -- . ':(exclude)$(notdir $(CURDIR))')" || { \
	  echo "make dist: $(SPINEL) has changes" >&2; exit 1; }
	@test "$(DIST_DIRTY)" = 1 || test -z "$$(git status --porcelain -- .)" || { \
	  echo "make dist: the checkout has changes (DIST_DIRTY=1 takes them)" >&2; exit 1; }
	rm -rf $(DIST_TREE) $(DIST_TREE).tar.gz
	mkdir -p $(DIST_TREE)/deps/spinel/vendor
	git ls-files -z | tar --null -T - -cf - | tar -xf - -C $(DIST_TREE)
	git -C $(SPINEL) archive HEAD ':(exclude)test' ':(exclude)benchmark' ':(exclude).github' | \
	  tar -xf - -C $(DIST_TREE)/deps/spinel
	cp -R $(SPINEL)/vendor/prism $(SPINEL)/vendor/rbs $(DIST_TREE)/deps/spinel/vendor/
	printf '%s\n%s\n' "$$(git -C $(SPINEL) rev-parse --short HEAD)" unreleased > $(DIST_TREE)/deps/spinel/.spinel-dist
	cp $(SPINEL)/lib/spinel_rt_responds_generated.h $(DIST_TREE)/deps/spinel/lib/
	cp -R $(PREGEN) $(DIST_TREE)/pregen
	cp -R $(IRB_LIBS_DIR) $(DIST_TREE)/deps/libs
	git -C $(SPINEL) rev-parse HEAD > $(DIST_TREE)/.fluxpinel-dist
	tar -C $(DIST_DIR) -czf $(DIST_TREE).tar.gz $(DIST_NAME)
	rm -rf $(DIST_TREE)
	@ls -l $(DIST_TREE).tar.gz

# The archive in a directory of its own (DIST_TEST): make install there
# with a ruby, a git and a curl that fail first on PATH (test/noruby,
# test/nonet), then the check of make test-install on the result.
DIST_TEST = $(BUILD)/dist-test
test-dist:
	$(MAKE) dist DIST_DIRTY=1
	rm -rf $(DIST_TEST)
	mkdir -p $(DIST_TEST)
	tar -xzf $(DIST_TREE).tar.gz -C $(DIST_TEST)
	cd $(DIST_TEST)/$(DIST_NAME) && PATH="$(CURDIR)/test/noruby:$(CURDIR)/test/nonet:$$PATH" MAKEFLAGS= \
	  $(MAKE) install PREFIX=$(CURDIR)/$(DIST_TEST)/prefix
	ruby test/install.rb $(CURDIR)/$(DIST_TEST)/prefix $(CURDIR)/$(DIST_TEST)/$(DIST_NAME) $(SPINEL)
	ruby test/xpin.rb $(CURDIR)/$(DIST_TEST)/prefix/bin $(CURDIR)/$(DIST_TEST)/prefix $(CURDIR)/$(DIST_TEST)/$(DIST_NAME) $(SPINEL)

# make rbenv-def: the definition of this version for ruby-build,
# RBENV_DEF_DIR/fluxpinel-VERSION, from tools/rbenv_def.in. It names
# DIST_URL, where the release puts the archive, and the SHA-256 of the
# archive that make dist wrote. rbenv reads the definitions of
# share/ruby-build of each plugin, so a clone of this repository in
# ~/.rbenv/plugins gives `rbenv install fluxpinel-VERSION`.
RBENV_DEF_DIR = share/ruby-build
DIST_URL = https://github.com/hasumikin/fluxpinel/releases/download/v$(FX_VERSION)/$(DIST_NAME).tar.gz
rbenv-def:
	@test -f $(DIST_TREE).tar.gz || { echo "make rbenv-def: no $(DIST_TREE).tar.gz. Run make dist" >&2; exit 1; }
	mkdir -p $(RBENV_DEF_DIR)
	sha=$$( (sha256sum $(DIST_TREE).tar.gz 2>/dev/null || shasum -a 256 $(DIST_TREE).tar.gz) | cut -d' ' -f1) && \
	  sed -e 's|@NAME@|$(DIST_NAME)|g' -e 's|@URL@|$(DIST_URL)|' -e "s|@SHA@|$$sha|" tools/rbenv_def.in \
	  > $(RBENV_DEF_DIR)/$(DIST_NAME)

# ruby-build with the definition and the archive of this checkout, into
# RBENV_TEST/prefix: the archive comes from RUBY_BUILD_CACHE_PATH, so
# ruby-build fetches nothing. Then the check of make test-install. A
# machine with no ruby-build skips the check.
RBENV_TEST = $(BUILD)/rbenv-test
RUBY_BUILD ?= $(firstword $(shell command -v ruby-build 2>/dev/null) \
                $(wildcard $(HOME)/.rbenv/plugins/ruby-build/bin/ruby-build))
ifeq ($(RUBY_BUILD),)
test-rbenv test-rbenv-archive:
	@echo "make $@: no ruby-build on this machine: skipped"
else
test-rbenv:
	$(MAKE) dist DIST_DIRTY=1
	$(MAKE) test-rbenv-archive

# The same check on the archive that is there, with no new make dist: a
# release checks the archive that it publishes.
test-rbenv-archive:
	$(MAKE) rbenv-def RBENV_DEF_DIR=$(RBENV_TEST)/defs
	rm -rf $(RBENV_TEST)/prefix
	PATH="$(CURDIR)/test/noruby:$(CURDIR)/test/nonet:$$PATH" MAKEFLAGS= \
	  RUBY_BUILD_CACHE_PATH=$(CURDIR)/$(DIST_DIR) RUBY_BUILD_DEFINITIONS=$(CURDIR)/$(RBENV_TEST)/defs \
	  $(RUBY_BUILD) $(DIST_NAME) $(CURDIR)/$(RBENV_TEST)/prefix
	ruby test/install.rb $(CURDIR)/$(RBENV_TEST)/prefix $(CURDIR) $(SPINEL)
	ruby test/xpin.rb $(CURDIR)/$(RBENV_TEST)/prefix/bin $(CURDIR)/$(RBENV_TEST)/prefix $(CURDIR) $(SPINEL)
endif

# Builds the spinel of SPINEL in place, with a make of its own: the
# variables of this make (BUILD, PREFIX) are not the ones of spinel.
deps:
	MAKEFLAGS= $(MAKE) -C $(SPINEL) deps
	MAKEFLAGS= $(MAKE) -C $(SPINEL) -j$(SPINEL_JOBS)
	$(MAKE) libs

clean:
	rm -rf $(BUILD)

.PHONY: all test park-audit guideline-audit host test-host test-embed test-valgrind oracle agree regress select-agree measure census why gem-oracle optcarrot deps gems libs install test-install test-xpin pregen test-bootstrap dist test-dist rbenv-def test-rbenv test-rbenv-archive \
        clean FORCE
