# ---- Test ----

TESTS := $(wildcard test/*.rb)
# Build-incompatible: regexp_unicode_casefold, regexp_unicode_ctype and
# string_succ_non_ascii_alnum pin what the Unicode case and type tables
# answer, and either RE_NO_UNICODE_* switch is the ASCII build that leaves
# both out.
ifneq (,$(findstring RE_NO_UNICODE_,$(RE_CASE_FLAGS)))
TESTS := $(filter-out test/regexp_unicode_casefold.rb test/regexp_unicode_ctype.rb test/string_succ_non_ascii_alnum.rb,$(TESTS))
endif
# Parser-incompatible: a program whose inline RBS annotations decide what
# it prints (`# spinel: needs-rbs-parser` in its header) runs only where
# the rbs C parser is fetched; without it the annotations are comments.
ifeq ($(wildcard $(RBS_INC)/rbs/parser.h),)
RBS_PARSER_SKIPPED := $(call rb_grep,-l '^\# spinel: needs-rbs-parser',test)
TESTS := $(filter-out $(RBS_PARSER_SKIPPED),$(TESTS))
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
# promote_int_min_overflow.rb. poly_int_gcd_lcm_overflow_raises pins the
# RangeError a boxed gcd, lcm or ceildiv past int64 raises, a Bignum under
# promote (promote_poly_int_gcd_lcm_overflow).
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
RAISE_MODE_PINS := test/pow_typed_negative_base_raises.rb test/literal_array_hash_capacity.rb test/float_to_r_bounded.rb test/rational_string_overflow.rb test/int_overflow_raises.rb test/int_overflow_op_assign.rb test/poly_int_overflow_raises.rb test/str_to_i_overflow.rb test/string_to_i_overflow_raises.rb test/bounded_counter_unchecked_add.rb test/float_to_int_out_of_range.rb test/bigrational_to_i_out_of_range.rb test/float_to_int_boundary.rb test/poly_call_legacy_abi_gate.rb test/poly_call_fast_abi_gate.rb test/poly_method_return_kinds.rb test/int_min_overflow_raises.rb test/poly_int_gcd_lcm_overflow_raises.rb test/masgn_boxed_ivar_slot_mismatch.rb test/array_index_sum_overflow.rb test/joint_guard_key_overflow.rb test/range_count_past_word_raises.rb test/range_first_n_past_word_raises.rb test/range_each_endless_past_word_raises.rb test/int_shr_negative_literal_raises.rb test/int_overflow_const_divisor.rb
ifeq ($(SPINEL_INT_OVERFLOW),promote)
TESTS := $(filter-out $(RAISE_MODE_PINS),$(TESTS))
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
WRAP_MODE_PINS := test/stack_overflow_unhandled.rb test/stack_overflow_rescued.rb test/thread_stack_overflow_unhandled.rb test/thread_stack_overflow_rescued.rb
TESTS := $(filter-out $(RAISE_MODE_PINS) test/promote_%.rb $(WRAP_MODE_PINS),$(TESTS))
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
# The tests a mode answers otherwise than its .expected, beyond the pins
# above, are in the mode's skip file, under two headings: "By design" for a
# test that pins what another mode answers, and "Gaps" for a wrong answer or
# C that does not build, which is where every gap of a mode is listed. A gap
# is taken off its list with its fix (`make gap-check` says when one passes).
ifneq ($(filter wrap promote,$(SPINEL_INT_OVERFLOW)),)
INT_OV_SKIP := $(shell grep -v '^\#' test/int-overflow/$(SPINEL_INT_OVERFLOW)-skip.txt 2>/dev/null)
TESTS := $(filter-out $(INT_OV_SKIP),$(TESTS))
endif
# A 32-bit target has a 32-bit Integer (lib/sp_types.h): a test that assumes
# the 64-bit one (values or arithmetic past 2^31, `Integer#size == 8`, a
# printed hash value, a 64-bit FFI width) says so in its first line and is
# not run there. `make CC='cc -m32'` on a 64-bit host is such a target.
ifeq ($(SPINEL_INT_BITS),32)
INT64_SKIPPED := $(call rb_grep,-l '^\# spinel: int64',test packages/*/test)
TESTS := $(filter-out $(INT64_SKIPPED),$(TESTS))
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
LINUX_SKIPPED := $(call rb_grep,-l '^\# spinel: linux',test packages/*/test)
TESTS := $(filter-out $(LINUX_SKIPPED),$(TESTS))
endif
# A test that opens an IPv6 socket (`# spinel: ipv6`) needs a host that has
# IPv6. One booted with it off (ipv6.disable=1, as some containers and VMs
# are) answers EAFNOSUPPORT to every AF_INET6 socket, under CRuby too, so such
# a test is not run there and the corpus summary names it.
IPV6_AVAILABLE := $(shell perl -MSocket -e 'socket(my $$s, AF_INET6, SOCK_STREAM, 0) or exit 1' 2>/dev/null && echo yes)
ifneq ($(IPV6_AVAILABLE),yes)
IPV6_SKIPPED := $(call rb_grep,-l '^\# spinel: ipv6',test)
TESTS := $(filter-out $(IPV6_SKIPPED),$(TESTS))
endif
# A platform that cannot give some tests their subject lists them in
# TEST_SKIP -- native Windows (win32.mk), for tests of what only a POSIX
# system answers -- and they are not run there.
# A test whose answer depends on how long something took (`# spinel: timing`
# in its header: a timeout, or a wait measured against a clock) can fail on
# a loaded machine with nothing wrong. TIMING_TESTS=0 leaves such tests out;
# the batch gate passes it, so they do not hold a batch, and the runs after a
# push (CI and the whole gate on ryzen9) keep them.
TIMING_TESTS ?= 1
ifeq ($(TIMING_TESTS),0)
TESTS := $(filter-out $(call rb_grep,-l '^\# spinel: timing',test),$(TESTS))
endif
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
TESTS_UNSHARDED := $(TESTS)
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
ALWAYS_PICK := $(call rb_grep,-lEf $(TEST_ALWAYS),test) $(wildcard test/tools_*.rb)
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
               $(call rb_grep,-lE '^require .(openssl|net/https).',packages/*/test),$(PKG_TESTS))
endif
ifneq ($(FFI_AVAILABLE),yes)
PKG_TESTS := $(filter-out packages/ffi/test/%.rb packages/fiddle/test/%.rb,$(PKG_TESTS))
endif
ifeq ($(SPINEL_INT_BITS),32)   # the same first-line marker as test/*.rb
PKG_TESTS := $(filter-out $(INT64_SKIPPED),$(PKG_TESTS))
endif
ifneq ($(shell uname -s),Linux)   # and `# spinel: linux`, as for test/*.rb
PKG_TESTS := $(filter-out $(LINUX_SKIPPED),$(PKG_TESTS))
endif
ifeq ($(TIMING_TESTS),0)   # and `# spinel: timing`, as for test/*.rb
PKG_TESTS := $(filter-out $(call rb_grep,-l '^\# spinel: timing',packages/*/test),$(PKG_TESTS))
endif
# sqlite3's tests need its extension, built only where libsqlite3 is
ifneq ($(SQLITE3_AVAILABLE),yes)
PKG_TESTS := $(filter-out packages/sqlite3/test/%.rb,$(PKG_TESTS))
endif
ifneq ($(TEST_SKIP),)
PKG_TESTS := $(filter-out $(TEST_SKIP),$(PKG_TESTS))
endif
PKG_TESTS_UNSHARDED := $(PKG_TESTS)
ifneq ($(TEST_SHARD),)
ifeq ($(TEST_ALWAYS),)
PKG_TESTS := $(call shard_pick,$(PKG_TESTS))
endif
endif

# ---- test-list ----
# `make test-list` prints each test this run leaves out, with why, one a
# line: reason, test, and where the reason is written, tab-separated. The
# run is the one SPINEL_INT_OVERFLOW (raise when unset), SPINEL_INT_BITS and
# this host and build pick, so `make test-list SPINEL_INT_OVERFLOW=promote`
# answers for the promote lane. `make test-list LIST=run` prints the tests
# that run instead. The reasons:
#   pin     the test pins an answer another mode gives by design
#   gap     the mode answers it wrongly today; the line goes with the fix
#   int64   `# spinel: int64`: not run where the Integer is 32 bits
#   marker  another `# spinel:` marker this host or build does not meet
#   host    this host or build cannot give the test its subject
# A test with two reasons is listed under the first of them. The packages
# whose tests run on demand (PKG_ONDEMAND) are in neither list. The target
# reads the lists above and decides nothing: TESTS is what runs.
TL_MODE := $(if $(filter promote wrap,$(SPINEL_INT_OVERFLOW)),$(SPINEL_INT_OVERFLOW),raise)
TL_SKIP_FILE := test/int-overflow/$(TL_MODE)-skip.txt
# A skip file's lines are gaps after a comment that begins "Gaps" and by
# design after one that begins "By design".
SKIP_GAPS_AWK := /^\# *Gaps/ { g = 1 } /^\# *By design/ { g = 0 } !/^\#/ && NF && g
TL_SKIP_GAPS = $(if $(INT_OV_SKIP),$(shell awk '$(SKIP_GAPS_AWK)' $(TL_SKIP_FILE)))
# Read the skip file once for the report, and leave other goals lazy.
ifneq ($(filter test-list,$(MAKECMDGOALS)),)
ifneq ($(LIST),run)
TL_SKIP_GAPS := $(TL_SKIP_GAPS)
endif
endif
TL_CATS := pins skipgap skippin wrappins promoteonly int64 rbsparser linux ipv6
TL_SET_pins = $(if $(filter-out raise,$(TL_MODE)),$(RAISE_MODE_PINS))
TL_WHY_pins := pin	RAISE_MODE_PINS (mk/test.mk)
TL_SET_skipgap = $(TL_SKIP_GAPS)
TL_WHY_skipgap := gap	$(TL_SKIP_FILE)
TL_SET_skippin = $(filter-out $(TL_SKIP_GAPS),$(INT_OV_SKIP))
TL_WHY_skippin := pin	$(TL_SKIP_FILE)
TL_SET_wrappins = $(if $(filter wrap,$(TL_MODE)),$(WRAP_MODE_PINS))
TL_WHY_wrappins := pin	WRAP_MODE_PINS (mk/test.mk)
TL_SET_promoteonly = $(if $(filter promote,$(TL_MODE)),,test/promote_%.rb)
TL_WHY_promoteonly := pin	promote_*.rb runs under promote only
TL_SET_int64 = $(INT64_SKIPPED)
TL_WHY_int64 := int64	\# spinel: int64
TL_SET_rbsparser = $(RBS_PARSER_SKIPPED)
TL_WHY_rbsparser := marker	\# spinel: needs-rbs-parser
TL_SET_linux = $(LINUX_SKIPPED)
TL_WHY_linux := marker	\# spinel: linux
TL_SET_ipv6 = $(IPV6_SKIPPED)
TL_WHY_ipv6 := marker	\# spinel: ipv6
TL_WHY_ := host	this host or build (mk/test.mk)
TL_OUT = $(sort $(filter-out $(TESTS_UNSHARDED),$(wildcard test/*.rb)) \
                $(filter-out $(PKG_ONDEMAND_TESTS) $(PKG_TESTS_UNSHARDED),$(wildcard packages/*/test/*.rb)))
tl_cat = $(firstword $(foreach c,$(TL_CATS),$(if $(filter $(TL_SET_$(c)),$(1)),$(c))))
tl_line = $(word 1,$(TL_WHY_$(2)))	$(1)	$(wordlist 2,99,$(TL_WHY_$(2)))
.PHONY: test-list
test-list:
ifeq ($(LIST),run)
	@: $(foreach t,$(TESTS) $(PKG_TESTS),$(info $(t)))
else
	@: $(foreach t,$(TL_OUT),$(info $(call tl_line,$(t),$(call tl_cat,$(t)))))
endif

# ---- gap-check ----
# `make gap-check` runs every test under a "Gaps" heading of the two skip
# files, each in its mode, and fails when one passes: the gap is fixed and
# its line is stale, so the lane should run the test again. It fails too for
# a line that names no test. A test that still fails is the expected answer.
# The pins are not checked: they answer otherwise by design. One of
# gate-nightly's legs, not the gate's: it compiles every gap, and a stale
# line can wait a day.
gate-nightly-legs: gap-check
gap-check:
	+@fail=0; n=0; \
	for m in promote wrap; do \
	  f=test/int-overflow/$$m-skip.txt; d=build/gap-check/$$m; \
	  gaps=$$(awk '$(SKIP_GAPS_AWK)' $$f); \
	  [ -n "$$gaps" ] || continue; \
	  oks=""; for t in $$gaps; do b=$${t#test/}; oks="$$oks $$d/$${b%.rb}.ok"; done; \
	  rm -f $$oks; \
	  $(MAKE) --no-print-directory -s -k SPINEL_INT_OVERFLOW=$$m TEST_RESULT_DIR=$$d TEST_SHARD= $$oks >/dev/null 2>&1; \
	  for t in $$gaps; do \
	    n=$$((n + 1)); b=$${t#test/}; r=$$(cat $$d/$${b%.rb}.ok 2>/dev/null); \
	    case "$$r" in \
	      PASS) echo "gap-check: $$t passes under --int-overflow=$$m: remove this line from $$f"; fail=1;; \
	      FAIL|ERR) ;; \
	      *) echo "gap-check: $$t ($$f) did not run: no such test?"; fail=1;; \
	    esac; \
	  done; \
	done; \
	if [ $$fail = 0 ]; then echo "gap-check: pass ($$n gaps, none passes)"; else echo "gap-check: FAIL ($$n gaps)"; exit 1; fi

pkg_of = $(word 2,$(subst /, ,$(1)))
PKG_TEST_TARGETS := $(foreach t,$(PKG_TESTS),$(TEST_RESULT_DIR)/pkg.$(call pkg_of,$(t)).$(notdir $(t:.rb=)).ok)
PKG_ONDEMAND_TARGETS := $(foreach t,$(PKG_ONDEMAND_TESTS),$(TEST_RESULT_DIR)/pkg.$(call pkg_of,$(t)).$(notdir $(t:.rb=)).ok)
pkg-ondemand-test: $(PKG_ONDEMAND_TARGETS)
	@bad=; for f in $(PKG_ONDEMAND_TARGETS); do \
	  grep -qx PASS "$$f" 2>/dev/null || bad="$$bad $$f"; \
	done; \
	if [ -n "$$bad" ]; then echo "pkg-ondemand-test: not passing:$$bad"; exit 1; fi; \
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
# share of a cache miss, so precompile it once per configuration. Use the
# same single-define variants as src/main.c (pch_variants). GCC
# finds the .gch on the include path. Clang needs an explicit -include-pch.
# Each variant dir also carries a copy of spinel_rt.h so gcc degrades to a
# normal textual include if the .gch is unusable. Key the directory on every
# flag used to build the header. Clang can silently accept a stale PCH built
# with a different -D, including the overflow mode (#4538). Clang records
# the header's absolute path in the .gch, so under clang the key also covers
# $(CURDIR). GCC's .gch does not depend on it, and the key is the PCH
# directory's name, which is on every test's compile line: with $(CURDIR) in
# it, no checkout's ccache entries served another checkout (1-4% hits on the
# corpus, 97% without it).
CC_VERSION := $(shell $(CC) --version 2>/dev/null)
CC_KIND := $(if $(findstring clang,$(CC_VERSION)),clang,gcc)
PCH_FLAGS = $(CFLAGS) $(SP_OV_DEFINE) -Werror $(TEST_WARN_SUPPRESS) $(SEC_FLAGS) $(GEN_FLAGS)
# The last explicit -O wins among ordinary flags. Leave opaque options
# (such as compiler response files) to the textual include on an override.
TEST_PCH_OPT := $(if $(filter-out -O% -Wno-% -ffp-contract=off -g -g0 -g1 -g2 -g3 -D% -U% -I%,$(CFLAGS)),,$(lastword $(filter -O%,$(CFLAGS))))
# Inspect the shell's argument words. Only options with self-contained
# inputs can share a header, even if the driver accepts other spellings.
TEST_LOCAL_CFLAGS := -O | -O[0-3] | -Og | -Os | -Oz | -Ofast | \
  -g | -g[0-3] | -D?* | -U?* | -std=* | -Wall | -Wextra | -Werror | -Werror=* | -Wno-* | \
  -ffp-contract=* | -fbracket-depth=* | -ffunction-sections | -fdata-sections | -fno-tree-sra | -fno-tree-dce | -fno-delete-null-pointer-checks | -Ilib/win32 | \
  -m32 | -msse2 | -mfpmath=* | -mcmodel=*
TEST_INDIRECT_OPTS := @* | --* | -specs | -specs=* | \
  -I* | -F* | -i* | -vfsoverlay* | --sysroot* | -resource-dir* | -B* | \
  -fmodule-file* | -fmodule-map-file* | -Xclang | -Xpreprocessor | -Xlinker | -Wp,*
# Apple clang's pair (common.mk, CC_COLD_FLAGS) reads no file: it is taken out
# of the words inspected. Another -Xclang option stays in them.
TEST_COLD_PAIR := -Xclang -fno-split-cold-code
TEST_OPENSSL_INCLUDE := $(if $(SPINEL_OPENSSL_LIBDIR),$(patsubst %/lib,%/include,$(SPINEL_OPENSSL_LIBDIR)))
# The Makefile may export the Homebrew OpenSSL search path itself. Include
# that directory's contents in the key. User-supplied search paths fall back.
TEST_MANAGED_INCLUDE := $(filter $(TEST_OPENSSL_INCLUDE),$(CPATH))
TEST_INCLUDE_ENV := $(strip $(filter-out $(TEST_MANAGED_INCLUDE),$(CPATH)) $(C_INCLUDE_PATH) $(SDKROOT))
TEST_INDIRECT_FLAGS := $(if $(TEST_INCLUDE_ENV),1,$(shell \
  for arg in $(subst $(TEST_COLD_PAIR),,$(CC)); do \
    case "$$arg" in ($(TEST_LOCAL_CFLAGS)) ;; (-* | @* | *=*) printf 1; exit;; esac; \
  done; \
  for arg in $(subst $(TEST_COLD_PAIR),,$(PCH_FLAGS)); do \
    case "$$arg" in ($(TEST_LOCAL_CFLAGS)) ;; (*) printf 1; exit;; esac; \
  done))
TEST_PCH_KEY := $(if $(TEST_INDIRECT_FLAGS),,$(shell tools/result_cache.sh pch-key "$(CC)" "$(CC_VERSION)" "$(TEST_MANAGED_INCLUDE)" $(PCH_FLAGS) $(if $(filter clang,$(CC_KIND)),'$(subst ','\'',$(CURDIR))')))
PCH_ROOT := build/pch/$(CC_KIND)-$(TEST_PCH_KEY)
TEST_HOST_OS := $(shell uname -s)
TEST_PCHS := $(if $(TEST_PCH_KEY),$(addsuffix /spinel_rt.h.gch,$(addprefix $(PCH_ROOT)/,plain nopoly novalues reopen)))
SP_LIB_HDRS := $(wildcard lib/*.h) $(PLATFORM_HDRS)

.PHONY: test-pch
test-pch: $(TEST_PCHS)

# A flag TEST_WARN_SUPPRESS or SEC_FLAGS adds that TEST_LOCAL_CFLAGS does not
# list turns the PCH and the result cache off for every test, with no message.
# Only the flags the build adds per compiler and target are checked: CC and
# CFLAGS are the user's, and so is any of the variables below when given on
# the command line or in the environment: the check is skipped then, and the
# run keeps the textual fallback.
TEST_PCH_FLAG_INPUTS := TEST_WARN_SUPPRESS SEC_FLAGS PLATFORM_FLAGS FP_FLAGS GEN_FLAGS
TEST_PCH_CHECKED_FLAGS = $(if $(filter-out file undefined,$(foreach v,$(TEST_PCH_FLAG_INPUTS),$(origin $(v)))),,$(TEST_WARN_SUPPRESS) $(SEC_FLAGS) $(GEN_FLAGS))
.PHONY: test-pch-flags-check
test-pch-flags-check:
	@for arg in $(subst $(TEST_COLD_PAIR),,$(TEST_PCH_CHECKED_FLAGS)); do \
	  case "$$arg" in ($(TEST_LOCAL_CFLAGS)) ;; (*) \
	    echo "test-pch-flags-check: TEST_WARN_SUPPRESS or SEC_FLAGS has $$arg, which TEST_LOCAL_CFLAGS does not list; add it there if it reads no file"; exit 1;; esac; \
	done

$(PCH_ROOT)/nopoly/spinel_rt.h.gch: PCH_TU_DEFINE := -DSP_TU_NO_POLY_RENDER=1
$(PCH_ROOT)/novalues/spinel_rt.h.gch: PCH_TU_DEFINE := -DSP_TU_NO_POLY_VALUES=1
$(PCH_ROOT)/reopen/spinel_rt.h.gch: PCH_TU_DEFINE := -DSP_TU_REOPENS_BUILTIN_CLASS=1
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
# The tags of a multi-file program's nodes are distinct (SPINEL_TAG_CHECK,
# comp_node_tag): a block's local or a pass's temporary is named from one,
# and a required file's nodes are counted within their own method or file.
test-run: tag-check-test
tag-check-test: $(SPINEL)
	@tmp=$$(mktemp -d /tmp/spinel-tagcheck.XXXXXX); ok=1; n=0; \
	for t in $$(grep -l 'require_relative' test/*.rb) $(wildcard test/*/main.rb); do \
	  n=$$((n + 1)); \
	  SPINEL_TAG_CHECK=1 $(SPINEL) "$$t" -c --force -o "$$tmp/t.c" >/dev/null 2>"$$tmp/t.err"; \
	  if ! grep -q '^spinel-tag-check: parsed=' "$$tmp/t.err"; then \
	    echo "tag-check-test: FAIL ($$t: no tag report, so nothing was checked)"; sed -n 1,5p "$$tmp/t.err"; ok=0; \
	  elif grep -q '^spinel-tag-check: tag ' "$$tmp/t.err"; then \
	    echo "tag-check-test: FAIL ($$t)"; grep '^spinel-tag-check' "$$tmp/t.err" | sed -n 1,5p; ok=0; fi; \
	  rm -f "$$tmp/t.c"; \
	done; \
	rm -rf "$$tmp"; [ $$ok = 1 ] && echo "tag-check-test: pass ($$n programs)" || exit 1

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

# share-strings-test (#6765) checks String identity and mutation through
# aliases. gate-props runs the corpus normally and under GC stress against
# the CRuby expectations. A compile that reaches the inference round cap
# also fails. The generated C checks below catch redundant dispatch,
# allocation and conversion on specific paths.
SHARE_TESTS = $(wildcard test/share/*.rb test/share_strings_*.rb) \
               $(call rb_grep,-l '^\# spinel: share$$',test packages/*/test)
# test/share_strings_copy_beside_alloc.rb runs at SPINEL_GC_STRESS=2 as
# well: a copy its roots lost can still read right at level 1.
ifneq ($(FFI_AVAILABLE),yes)
SHARE_SKIP = test/share/share_strings_fiddle.rb packages/ffi/test/%.rb packages/fiddle/test/%.rb
endif
# The test/rbs-seed programs that have an .expected (their CRuby answer) run
# under the flag too, with their signatures (--rbs test/rbs-seed/sig, added by
# tools/share_strings_one.sh): a seed pins a slot's type, so the inferred
# types differ from those for the same program without signatures, and no
# program without signatures exercises them. A program that cannot run this way carries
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
	f=test/share/frozen_literal_retention.rb; \
	if ! $(SPINEL) "$$f" -c --no-line-map -o "$$tmp/literals.c" >"$$tmp/out" 2>&1 || \
	   grep -Fq "$$f" "$$tmp/literals.c"; then \
	  echo "share-strings-test: FAIL (a discarded arm retained its file name)"; ok=0; \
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
# dsend-table-test: test/dsend_table_*.rb, which the corpus runs as it runs
# every test, run again with SPINEL_DSEND=table at compile time (a send by
# a run-time name through the run-time method table, src/codegen_dsend.c),
# into a results directory of their own. The switch is temporary: it goes
# when the compiler chooses the table itself.
DSEND_TABLE_DIR = build/test-results-dsend-table
DSEND_TABLE_OKS = $(patsubst test/%.rb,$(DSEND_TABLE_DIR)/%.ok,$(wildcard test/dsend_table_*.rb))
.PHONY: dsend-table-test
dsend-table-test: $(SPINEL) $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@rm -rf $(DSEND_TABLE_DIR); \
	SPINEL_DSEND=table $(MAKE) --no-print-directory TEST_RESULT_DIR=$(DSEND_TABLE_DIR) $(DSEND_TABLE_OKS) >/dev/null; \
	ok=1; for f in $(DSEND_TABLE_OKS); do \
	  if [ "$$(head -1 $$f 2>/dev/null)" != PASS ]; then ok=0; echo "dsend-table-test: FAIL $$f"; cat $$f.diff $$f.err 2>/dev/null; fi; \
	done; \
	if [ $$ok = 1 ]; then echo "dsend-table-test: pass"; else exit 1; fi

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

# Exercise the binding count without compiling a 65,536-argument Ruby program.
.PHONY: view-mark-test
view-mark-test: build/view-mark-test
	build/view-mark-test

build/view-mark-test: tools/view_mark_test.c $(filter-out build/csrc/main.o,$(SPINEL_OBJ)) $(SP_PARSE_OBJ) build/csrc/re_lit_check.o $(RE_OBJ) $(PRISM_LIB) $(INLINE_RBS_LIBS) $(PLATFORM_OBJ)
	$(CC) $(CFLAGS) -Isrc -I$(PRISM_INC) $^ $(PLATFORM_LIBS) -lm $(LDFLAGS) $(SPINEL_LDFLAGS) -o $@

test-run: view-mark-test

# ied_walk walks an elsif ladder with its own stack: the 260-arm ladders
# of test/elsif_ladder_flat_deep.rb compile under a 3 MiB stack.
# One of test-run's legs.
.PHONY: elsif-ladder-stack-test
elsif-ladder-stack-test: $(SPINEL)
	@SPINEL="$(SPINEL)" sh tools/elsif_ladder_stack_test.sh

test-run: elsif-ladder-stack-test

# The nullable-int analysis walks an elsif chain in one frame: a 2500-arm
# ladder in a method compiles under an 8 MiB stack. One of test-run's legs.
.PHONY: nn-ladder-stack-test
nn-ladder-stack-test: $(SPINEL)
	@SPINEL="$(SPINEL)" sh tools/nn_ladder_stack_test.sh

test-run: nn-ladder-stack-test

# Five analysis walks use their own stack: a 2500-arm ladder in a method
# and at the top level compiles under a 6 MiB stack. One of test-run's legs.
.PHONY: tree-walk-stack-test
tree-walk-stack-test: $(SPINEL)
	@SPINEL="$(SPINEL)" sh tools/tree_walk_stack_test.sh

test-run: tree-walk-stack-test

# The type inference and the scope walk keep little stack per link of a call
# chain: a 7000-link << chain compiles under an 8 MiB stack. One of
# test-run's legs.
.PHONY: call-chain-stack-test
call-chain-stack-test: $(SPINEL)
	@SPINEL="$(SPINEL)" sh tools/call_chain_stack_test.sh

test-run: call-chain-stack-test

# Emission recurses at most 256 links into a receiver chain: an Array
# append, an Integer and a String `+`, and a method-call chain of 2500
# links each compile under an 8 MiB stack. One of test-run's legs.
.PHONY: emit-chain-stack-test
emit-chain-stack-test: $(SPINEL)
	@SPINEL="$(SPINEL)" sh tools/emit_chain_stack_test.sh

test-run: emit-chain-stack-test

# main_body_split cuts a large top level even when a file required in a
# dropped branch has a method with a `return`, and keeps it whole for a real
# top-level return. One of test-run's legs.
.PHONY: main-split-required-return-test
main-split-required-return-test: $(SPINEL)
	@SPINEL="$(SPINEL)" sh tools/main_split_required_return_test.sh

test-run: main-split-required-return-test

# An instance_variable_set in a file required in a dropped branch gives no
# class a slot. One of test-run's legs.
.PHONY: dropped-file-ivar-set-test
dropped-file-ivar-set-test: $(SPINEL)
	@SPINEL="$(SPINEL)" sh tools/dropped_file_ivar_set_test.sh

test-run: dropped-file-ivar-set-test

# A super's Object#inspect shows the ivars only of a class an inspect reaches:
# one never inspected keeps no ivar rank. One of test-run's legs.
.PHONY: inspect-super-reach-test
inspect-super-reach-test: $(SPINEL)
	@SPINEL="$(SPINEL)" sh tools/inspect_super_reach_test.sh

test-run: inspect-super-reach-test

# A boxed receiver's freeze marks only the classes it can hold: a
# String-or-nil's leaves a class no ivar rank. One of test-run's legs.
.PHONY: freeze-poly-bound-test
freeze-poly-bound-test: $(SPINEL)
	@SPINEL="$(SPINEL)" sh tools/freeze_poly_bound_test.sh

test-run: freeze-poly-bound-test

# A Hash[untyped, untyped] seed takes a String-keyed Hash the program keeps
# filling. One of test-run's legs.
.PHONY: rbs-untyped-hash-alias-test
ifeq ($(wildcard $(RBS_INC)/rbs/parser.h),)
# Only re-read the fetched source lists when this is the sole build goal.
# A wider build must see the same parser configuration in all its legs.
ifeq ($(sort $(MAKECMDGOALS)),deps rbs-untyped-hash-alias-test)
rbs-untyped-hash-alias-test: deps
	@$(MAKE) --no-print-directory $@
else
rbs-untyped-hash-alias-test:
	@echo "rbs-untyped-hash-alias-test: skipped (parser absent at startup; run 'make deps' separately)"
endif
else
rbs-untyped-hash-alias-test: rbs-seed-extractor $(SP_RT_LIB)
	@SPINEL="$(SPINEL)" sh tools/rbs_untyped_hash_alias_test.sh
endif

test-run: rbs-untyped-hash-alias-test

test: test-pch-flags-check lib/spinel_rt_responds_generated.h $(SPINEL_TIMEOUT) cext-header-test cext-gc-test cext-exceptions-test cext-recorder-test cext-compiler-test cext-threads-test concat-repr-test
	@if [ -z "$(TIMEOUT_BIN)" ]; then \
	  echo "WARNING: no 'timeout'/'gtimeout' on PATH -- tests run with NO time limit."; \
	  echo "         A hanging test will hang this run until the CI job's own limit."; \
	fi
	+@$(MAKE) --no-print-directory clean-test-results
	+@$(MAKE) $(TEST_JOBS) --no-print-directory test-run

# The actual run. rbs-test golden-checks the RBS extractor (cheap, C-only).
# rbs-seed-test checks the seeds actually reach the analyzer (incl. nested
# classes, #1417).
test-run: int-min-test timing-test signal-default-test source-marker-test magic-comment-test rbs-test rbs-seed-test inline-rbs-test re-lit-test value-pos-test value-edges-check implied-calls-check implied-calls-test node-kinds-check package-facts-check reject-test cli-opts-test link-names-test detach-splice-test openssl-link-test link-order-test reach-test defer-refusals-test check-stores-test backtrace-test gc-minor-test gc-phases-test gc-stress-test gc-none-test no-bigint-test no-alloc-report-test gc-nogc-poll-test threaded-render-test gc-locality-test byref-capture-test thread-puts-test ext-test ext-cruby-test test-corpus-summary

# The test/*.rb corpus (and the bundled packages') on its own, without the
# C-side legs: what a 32-bit target runs (`make test-corpus CC='cc -m32'`),
# whose CRuby extension leg and rbs tooling have no 32-bit toolchain to
# build against.
test-corpus: test-pch-flags-check lib/spinel_rt_responds_generated.h $(SPINEL_TIMEOUT)
	+@$(MAKE) --no-print-directory clean-test-results
	+@$(MAKE) $(TEST_JOBS) --no-print-directory test-corpus-summary
.PHONY: test-corpus-results
# The tests that took TEST_HEAVY_SECS or more the last time they ran start
# first, so that none of them is still running alone after the rest are
# done: each run writes its seconds under TEST_TIME_DIR (not when the result
# came from the cache), which clean-test-results leaves alone.
TEST_TIME_DIR ?= build/test-times
TEST_HEAVY_SECS ?= 15
# Only the make scheduling the corpus needs to read the timing files.
# test and test-corpus invoke these goals in a sub-make after cleanup.
ifneq ($(filter test-run test-corpus-summary test-corpus-results,$(MAKECMDGOALS)),)
TEST_HEAVY := $(patsubst $(TEST_TIME_DIR)/%,$(TEST_RESULT_DIR)/%,$(shell [ -d $(TEST_TIME_DIR) ] && \
  grep -rlE '^([0-9]{3,}|[0-9]{2})$$' $(TEST_TIME_DIR) 2>/dev/null | \
  while read -r f; do [ "$$(cat "$$f")" -ge $(TEST_HEAVY_SECS) ] && echo "$$f"; done))
endif
TEST_ALL_TARGETS := $(TEST_TARGETS) $(PKG_TEST_TARGETS)
test-corpus-results: $(filter $(TEST_HEAVY),$(TEST_ALL_TARGETS)) $(filter-out $(TEST_HEAVY),$(TEST_ALL_TARGETS))
# Batch the paths because absolute names for every stamp can exceed ARG_MAX.
# Count each status once per file, without printing the file names.
test-corpus-summary: test-corpus-results
	@if [ -z "$(TIMEOUT_BIN)" ]; then echo "Note: no 'timeout' command found; running without time limits."; fi
	@$(if $(IPV6_SKIPPED),echo "Note: this host has no IPv6; skipped $(words $(IPV6_SKIPPED)) tests: $(IPV6_SKIPPED)",:)
	@if [ -t 1 ]; then printf '\n'; fi
	@stamps=$$(find "$(TEST_RESULT_DIR)" -maxdepth 1 -name '*.ok' -type f -exec \
	  awk 'match($$0, /^(PASS|FAIL|ERR)/) { s=substr($$0,1,RLENGTH); if (!seen[FILENAME,s]++) print s }' {} +) || exit 1; \
	count_stamps() { printf '%s\n' "$$stamps" | grep "$$1" | wc -l; }; \
	pass=$$(count_stamps '^PASS'); fail=$$(count_stamps '^FAIL'); err=$$(count_stamps '^ERR'); \
	if [ $$pass -eq 0 ] || [ $$fail -ne 0 ] || [ $$err -ne 0 ]; then \
		for f in "$(TEST_RESULT_DIR)"/*.ok; do \
		  [ -f "$$f" ] || continue; \
		  status=; IFS= read -r status < "$$f" || [ -n "$$status" ] || continue; \
		  bn=$${f##*/}; bn=$${bn%.ok}; \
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
	  printf '#include <stdio.h>\n#include "ret.h"\nint main(void) { Init_return(); fprintf(stderr, "host\\n"); return 0; }\n' > "$$tmp/return_host.c"; \
	  if $(SPINEL) test/ext/at_exit_return.rb -c --no-line-map --ext-init Init_return -o "$$tmp/ret.c" >"$$tmp/ret.err" 2>&1 && \
	     $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" "$$tmp/return_host.c" "$$tmp/ret.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/ret" 2>>"$$tmp/ret.err"; then \
	    "$$tmp/ret" > "$$tmp/out" 2>&1; rc=$$?; \
	    printf 'init ensured\nhost\nexit hook\nfinal\n' | cmp -s - "$$tmp/out" && [ $$rc -eq 0 ] || \
	      { echo "ext-test: FAIL (early return from init)"; cat "$$tmp/out"; ok=0; }; \
	  else echo "ext-test: FAIL (init with ensure did not compile)"; sed -n 1,6p "$$tmp/ret.err"; ok=0; fi; \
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
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib test/ext/pic_host.c $(PLATFORM_OBJ) $(LDFLAGS) $(DL_LIBS) -o "$$tmp/phost" 2>"$$tmp/cc.err"; then \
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
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) test/ext/threads_pic_host.c $(PLATFORM_OBJ) $(LDFLAGS) $(DL_LIBS) -o "$$tmp/tphost" 2>"$$tmp/cc.err"; then \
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
	    elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib test/ext/pic_pkg_host.c $(PLATFORM_OBJ) $(LDFLAGS) $(DL_LIBS) -o "$$tmp/qhost" 2>"$$tmp/cc.err"; then \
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
	  if ! $(SPINEL) test/ext/all_builtins.rb -c --no-line-map --ext-init Init_ext_all_builtins \
	      --ext-class all -o "$$tmp/ab.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (all_builtins emission)"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib test/ext/all_builtins_host.c "$$tmp/ab.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/abhost" 2>"$$tmp/cc.err"; then \
	    "$$tmp/abhost" > "$$tmp/out" 2>&1; rc=$$?; \
	    printf '[1, 2]\n[1, 2, 3]\n[3, 3, 1, 1, 2, 2]\n' | cmp -s - "$$tmp/out" && [ $$rc -eq 0 ] || \
	      { echo "ext-test: FAIL (--ext-class all lost a builtins/ method, or status $$rc)"; cat "$$tmp/out"; ok=0; }; \
	  else echo "ext-test: FAIL (all_builtins host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	  if ! $(SPINEL) test/ext/all_builtins_process.rb -c --no-line-map --ext-init Init_ext_all_builtins_process \
	      --ext-class all -o "$$tmp/abp.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (all_builtins_process emission)"; ok=0; \
	  elif grep -q 'SPINEL_USES_THREADS\|"detach"' "$$tmp/abp.c"; then \
	    echo "ext-test: FAIL (--ext-class all exported builtins/process_detach.rb's Process.detach)"; ok=0; \
	  fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/numeric_sub.rb -c --no-line-map --ext-init Init_ext_numeric_sub \
	      --ext-entry ExtNumeric.make --ext-class ExtNumeric::Meters -o "$$tmp/m.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (--ext-class emission of a Numeric subclass)"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" test/ext/numeric_sub_host.c "$$tmp/m.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/nshost" 2>"$$tmp/cc.err"; then \
	    "$$tmp/nshost" > "$$tmp/out" 2>&1; rc=$$?; \
	    cmp -s "$$tmp/out" test/ext/expected_numeric_sub && [ $$rc -eq 0 ] || { echo "ext-test: FAIL (Numeric subclass host output mismatch, or status $$rc)"; diff -u test/ext/expected_numeric_sub "$$tmp/out" || true; ok=0; }; \
	  else echo "ext-test: FAIL (Numeric subclass host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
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
	  if ! $(SPINEL) test/ext/methods_rec.rb -c --no-line-map --ext-init Init_ext_methods_rec \
	      --ext-class all -o "$$tmp/k.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (--ext-class record emission)"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" test/ext/methods_rec_host.c "$$tmp/k.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/rechost" 2>"$$tmp/cc.err"; then \
	    "$$tmp/rechost" > "$$tmp/out" 2>&1; rc=$$?; \
	    cmp -s "$$tmp/out" test/ext/expected_methods_rec && [ $$rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class record host output mismatch, or status $$rc)"; diff -u test/ext/expected_methods_rec "$$tmp/out" || true; ok=0; }; \
	    SPINEL_GC_STRESS=1 "$$tmp/rechost" > "$$tmp/out" 2>&1; rc=$$?; \
	    cmp -s "$$tmp/out" test/ext/expected_methods_rec && [ $$rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class record host output mismatch under GC stress, or status $$rc)"; diff -u test/ext/expected_methods_rec "$$tmp/out" || true; ok=0; }; \
	  else echo "ext-test: FAIL (--ext-class record host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/freeze_guard.rb -c --no-line-map --ext-init Init_ext_freeze \
	      --ext-entry ExtFreeze.both,ExtFreeze.hit,ExtFreeze.touch --ext-class ExtFreeze::In -o "$$tmp/fz.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (--ext-class freeze emission)"; ok=0; \
	  else for k in In Out; do \
	    awk "/sp_$${k}_bump\(sp_$${k} \*self\) \{/,/^}/" "$$tmp/fz.c" | grep -Fq sp_gc_is_frozen || \
	      { echo "ext-test: FAIL (a store of $$k does not ask the frozen bit a host can set)"; ok=0; }; \
	  done; fi; \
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
	  for t in int:ExtSPI:3:4 float:ExtSPF:0.75:0.25 bool:ExtSPB:1:0; do \
	    set -- $$(echo "$$t" | tr : ' '); f=$$1; m=$$2; a=$$3; b=$$4; \
	    if ! $(SPINEL) test/ext/scalar_param_$$f.rb -c --no-line-map --ext-init Init_ext_scalar_param \
	        --ext-entry $$m.fit,$$m.sum -o "$$tmp/s.c" >/dev/null 2>&1; then \
	      echo "ext-test: FAIL (scalar_param_$$f emission)"; ok=0; \
	    elif ! awk '/^struct sp_Holder_s \{/,/^\}/' "$$tmp/s.c" | grep -Fq 'sp_Base * iv_model;'; then \
	      echo "ext-test: FAIL (an --ext-entry's $$f parameter was seeded as any value and boxed @model)"; ok=0; \
	    elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" -DSP_LIB=$$m -DSP_A=$$a -DSP_B=$$b test/ext/scalar_param_host.c "$$tmp/s.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/shost" 2>"$$tmp/cc.err"; then \
	      "$$tmp/shost" > "$$tmp/out" 2>&1; rc=$$?; \
	      if [ $$f = bool ]; then e='1 1\n0 2\n'; else e='1 1\n1 2\n'; fi; \
	      printf "$$e" | cmp -s - "$$tmp/out" && [ $$rc -eq 0 ] || \
	        { echo "ext-test: FAIL (scalar_param_$$f host output mismatch, or status $$rc)"; cat "$$tmp/out"; ok=0; }; \
	    else echo "ext-test: FAIL (scalar_param_$$f host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	  done; \
	  if ! $(SPINEL) test/ext/const_recv_waits.rb -c --no-line-map --ext-init Init_ext_crw \
	      --ext-entry ExtCRW.fit,ExtCRW.kind -o "$$tmp/c.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (const_recv_waits emission)"; ok=0; \
	  elif ! awk '/^struct sp_Holder_s \{/,/^\}/' "$$tmp/c.c" | grep -Fq 'sp_Base * iv_model;'; then \
	    echo "ext-test: FAIL (a call on a constant walked before its value took a builtin's answer and boxed @model)"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" test/ext/const_recv_waits_host.c "$$tmp/c.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/chost" 2>"$$tmp/cc.err"; then \
	    "$$tmp/chost" > "$$tmp/out" 2>&1; rc=$$?; \
	    printf '1\n2\n' | cmp -s - "$$tmp/out" && [ $$rc -eq 0 ] || \
	      { echo "ext-test: FAIL (const_recv_waits host output mismatch, or status $$rc)"; cat "$$tmp/out"; ok=0; }; \
	  else echo "ext-test: FAIL (const_recv_waits host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
	fi; \
	if [ $$ok -eq 1 ]; then \
	  if ! $(SPINEL) test/ext/copy_hook.rb -c --no-line-map --ext-init Init_ext_copy \
	      --ext-entry ExtCopy.basket,ExtCopy.crate,ExtCopy.tray --ext-class all -o "$$tmp/cp.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (--ext-class copy hook emission)"; ok=0; \
	  elif ! grep -Fq 'SP_INSTALL_HOOK(sp_user_init_copy_hook' "$$tmp/cp.c"; then \
	    echo "ext-test: FAIL (a host's dup would not run initialize_copy)"; ok=0; \
	  else for k in Basket Crate Tray; do \
	    awk '/^static void sp_user_init_copy_dispatch\(.*\{/,/^}/' "$$tmp/cp.c" | grep -Eq "sp_$${k}[A-Za-z_]*initialize_copy" || \
	      { echo "ext-test: FAIL (the copy hook leaves out $$k)"; ok=0; }; \
	  done; fi; \
	  if ! $(SPINEL) test/ext/copy_hook_alias.rb -c --no-line-map --ext-init Init_ext_copya \
	      --ext-entry ExtCopyAlias.tray --ext-class all -o "$$tmp/cpa.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (--ext-class emission of an aliased copy hook)"; ok=0; \
	  elif ! grep -Eq 'case [0-9]+: sp_Tray_copy_from\(' "$$tmp/cpa.c"; then \
	    echo "ext-test: FAIL (a host's dup would not run an aliased initialize_copy)"; ok=0; \
	  fi; \
	  if ! $(SPINEL) test/ext/copy_hook_object.rb -c --no-line-map --ext-init Init_ext_copyo \
	      --ext-entry ExtCopyObject.bin --ext-class all -o "$$tmp/cpo.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (--ext-class emission of a copy hook of Object)"; ok=0; \
	  elif ! grep -Fq 'SP_INSTALL_HOOK(sp_user_init_copy_hook' "$$tmp/cpo.c"; then \
	    echo "ext-test: FAIL (a host's dup would not run the initialize_copy of Object)"; ok=0; \
	  elif ! $(CC) -O0 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" -c "$$tmp/cpo.c" -o "$$tmp/cpo.o" 2>"$$tmp/cc.err"; then \
	    echo "ext-test: FAIL (the copy hook of Object did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; \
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
	  if ! $(SPINEL) test/ext/writers_kind.rb -c --no-line-map --ext-init Init_ext_writers \
	      --ext-class all -o "$$tmp/k.c" >/dev/null 2>&1; then \
	    echo "ext-test: FAIL (--ext-class writer emission)"; ok=0; \
	  elif $(CC) -O1 -w $(PLATFORM_FLAGS) -Ilib -I"$$tmp" test/ext/writers_kind_host.c "$$tmp/k.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/wkhost" 2>"$$tmp/cc.err"; then \
	    for gc in 0 1; do \
	      if [ $$gc = 1 ]; then SPINEL_GC_STRESS=1 "$$tmp/wkhost" > "$$tmp/out" 2>&1; rc=$$?; else "$$tmp/wkhost" > "$$tmp/out" 2>&1; rc=$$?; fi; \
	      cmp -s "$$tmp/out" test/ext/expected_writers_kind && [ $$rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class writer host output mismatch, GC stress $$gc, or status $$rc)"; diff -u test/ext/expected_writers_kind "$$tmp/out" || true; ok=0; }; \
	    done; \
	  else echo "ext-test: FAIL (--ext-class writer host C did not compile)"; sed -n 1,6p "$$tmp/cc.err"; ok=0; fi; \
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
	t=$$(grep -l '^\# spinel: defer-refusals: ' test/defer/*.rb | head -1); \
	$(SPINEL) "$$t" -c --defer-refusals --plan-check --emit-rbs -o "$$tmp/p.rbs" >"$$tmp/p.out" 2>&1; \
	grep -q '^plan-check: ucall-resolver:' "$$tmp/p.out" || \
	  { echo "defer-refusals-test: FAIL ($$t: --emit-rbs returned ahead of the --plan-check report)"; ok=0; }; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "defer-refusals-test: pass"; else exit 1; fi

.PHONY: analysis-forms-test
# One of test-run's legs, named here beside its recipe.
test-run: analysis-forms-test
# The analysis' compile-time forms (a class body's table loop), run as the
# graph load model runs them: under their test-only switch, the programs of
# test/analysis-forms/ and the table-loop tests against their .expected, and
# the table-loop refusals refused (tools/analysis_forms_check.sh). Its
# programs run through xargs, outside the job server, NPROC at a time (or
# ANALYSIS_FORMS_JOBS), as method-table-check's compiles do.
analysis-forms-test: $(SPINEL) $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@ANALYSIS_FORMS_JOBS=$(or $(ANALYSIS_FORMS_JOBS),$(NPROC)) tools/analysis_forms_check.sh $(SPINEL)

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
DECISION_TESTS = $(call rb_grep,-l '^\# spinel: decisions$$',test test/fixtures/decisions)
DECISION_KINDS = aon-get case-root fetch-inert fetch-slot gc-save hc-cobound hc-joint index-sum inline-force masgn-root nn-inb nn-read no-alloc \
                 pd-hoist pow-int push-slot root-context root-elide root-frame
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
	$(SPINEL) test/type_clone_by_arg.rb -c --no-line-map -o "$$tmp/tc.c" >/dev/null 2>&1 && \
	  [ "$$(grep -Ec '^static (inline SP_ALWAYS_INLINE )?sp_RbVal sp_SR_s_number_ts[0-9]*\(.*;' "$$tmp/tc.c")" = 1 ] && \
	  ! grep -Eq '^static (inline SP_ALWAYS_INLINE )?sp_RbVal sp_SR_s_rand_ts[0-9]*\(' "$$tmp/tc.c" && grep -q '^static .*sp_int sp_SR_s_below(sp_int ' "$$tmp/tc.c" || \
	  { echo "decisions-test: FAIL (a type clone of SR.number or SR.rand other than the Integer Range one answers a boxed value)"; ok=0; }; \
	n=$$(printf 'm%0700d' 0); \
	printf 'class Sprites\n  def initialize; @s = [[1, 2], [3]]; end\n  def %sa(i) = @s[i].size\n  def %sb(i) = @s[i].first\nend\ns = Sprites.new\np s.%sa(0), s.%sb(1)\n' $$n $$n $$n $$n > "$$tmp/long.rb"; \
	$(SPINEL) --decisions-log="$$tmp/long.keys" "$$tmp/long.rb" -c -o "$$tmp/o.c" >/dev/null 2>&1; \
	grep -q "#$${n}a$$" "$$tmp/long.keys" && grep -q "#$${n}b$$" "$$tmp/long.keys" || \
	  { echo "decisions-test: FAIL (two methods whose names differ after 700 characters do not each have a key)"; ok=0; }; \
	for f in $(DECISION_TESTS); do \
	  t=$${f##*/}; t=$$tmp/$${t%.rb}; \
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
	    t=$${f##*/}; t=$$tmp/$${t%.rb}; \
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
	printf '#!/bin/sh\nprintf "%%s\\n" "$$*" >> "$$0.args"\nexec cc "$$@"\n' > "$$tmp/ccwrap"; \
	chmod +x "$$tmp/ccwrap"; \
	printf '#!/bin/sh\nprintf "%%s\\n" "$$*" >> "$$0.args"\necho "#define __unix__ 1"\n' > "$$tmp/hostcc"; \
	chmod +x "$$tmp/hostcc"; \
	$(SPINEL) --cc="$$tmp/hostcc" "$$tmp/p.rb" --print-build >"$$tmp/probe.out" 2>&1 && \
	  [ "$$(wc -l < "$$tmp/hostcc.args")" -eq 1 ] && \
	  grep -Eqx -- '-E -dM -x c (/dev/null|NUL)' "$$tmp/hostcc.args" || \
	  { echo "cli-opts-test: FAIL (--print-build should only probe hosted compiler predefines)"; cat "$$tmp/probe.out" "$$tmp/hostcc.args"; ok=0; }; \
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
	for f in --emit-rbs --emit-types --emit-symbol-map; do \
	  if $(SPINEL) "$$tmp/p.rb" $$f -o "$$tmp/no/such/dir/out" >"$$tmp/w.out" 2>&1; then \
	    echo "cli-opts-test: FAIL ($$f to a path that cannot be written exited 0)"; ok=0; fi; \
	  if grep -q '^Wrote' "$$tmp/w.out"; then \
	    echo "cli-opts-test: FAIL ($$f to a path that cannot be written said it wrote it)"; ok=0; fi; \
	done; \
	$(SPINEL) -g test/debug/ivar_nil_before_setup.rb -o "$$tmp/dbg" >"$$tmp/dbg.out" 2>&1 && \
	  "$$tmp/dbg" 2>&1 | cmp -s - test/debug/ivar_nil_before_setup.rb.expected || \
	  { echo "cli-opts-test: FAIL (a -g build did not raise NoMethodError for an unset ivar, #5960)"; ok=0; }; \
	$(SPINEL) -g test/debug/ivar_hash_merge_poly_key.rb -o "$$tmp/dbgm" >"$$tmp/dbgm.out" 2>&1 && \
	  "$$tmp/dbgm" 2>&1 | cmp -s - test/debug/ivar_hash_merge_poly_key.rb.expected || \
	  { echo "cli-opts-test: FAIL (a -g build's ivar nil test went ahead of the merge receiver's hold)"; sed -n 1,3p "$$tmp/dbgm.out"; ok=0; }; \
	$(SPINEL) -g test/debug/ivar_nil_attr_writer.rb -o "$$tmp/dbgw" >"$$tmp/dbgw.out" 2>&1 && \
	  "$$tmp/dbgw" 2>&1 | cmp -s - test/debug/ivar_nil_attr_writer.rb.expected || \
	  { echo "cli-opts-test: FAIL (a -g build stored through an unset ivar's nil on an attribute write: test/debug/ivar_nil_attr_writer.rb)"; sed -n 1,3p "$$tmp/dbgw.out"; ok=0; }; \
	$(SPINEL) -g test/debug/ivar_nil_test_raising_arm.rb -o "$$tmp/dbgr">"$$tmp/dbgr.out" 2>&1 && \
	  "$$tmp/dbgr" 2>&1 | cmp -s - test/debug/ivar_nil_test_raising_arm.rb.expected || \
	  { echo "cli-opts-test: FAIL (a -g build's ivar nil test hid that the call behind it only raises: test/debug/ivar_nil_test_raising_arm.rb)"; sed -n 1,3p "$$tmp/dbgr.out"; ok=0; }; \
	$(SPINEL) -g test/each_block_value_forwarded_untyped_ivar.rb -o "$$tmp/dbge" >"$$tmp/dbge.out" 2>&1 && \
	  "$$tmp/dbge" 2>&1 | cmp -s - test/each_block_value_forwarded_untyped_ivar.rb.expected || \
	  { echo "cli-opts-test: FAIL (a -g build's ivar nil test hid that the call behind it only raises: test/each_block_value_forwarded_untyped_ivar.rb)"; sed -n 1,3p "$$tmp/dbge.out"; ok=0; }; \
	$(SPINEL) -g test/send_forward_builtin_receiver_helper.rb -o "$$tmp/dbgs" >"$$tmp/dbgs.out" 2>&1 && \
	  "$$tmp/dbgs" 2>&1 | cmp -s - test/send_forward_builtin_receiver_helper.rb.expected || \
	  { echo "cli-opts-test: FAIL (a -g build's ivar nil test hid that the call behind it only raises: test/send_forward_builtin_receiver_helper.rb)"; sed -n 1,3p "$$tmp/dbgs.out"; ok=0; }; \
	$(SPINEL) -I test/require_load_path test/require_load_path/main.rb -o "$$tmp/lp" >"$$tmp/lp.out" 2>&1 && \
	  "$$tmp/lp" 2>&1 | cmp -s - test/require_load_path/main.rb.expected || \
	  { echo "cli-opts-test: FAIL (a file reached by -I require and by require_relative loaded twice, or a require naming the .rb found nothing)"; ok=0; }; \
	$(SPINEL) -I . test/include_guarded_hook_beside_gem.rb -o "$$tmp/ownbi" >"$$tmp/ownbi.out" 2>&1 && \
	  "$$tmp/ownbi" >"$$tmp/ownbi.txt" && cmp -s "$$tmp/ownbi.txt" test/include_guarded_hook_beside_gem.rb.expected || \
	  { echo "cli-opts-test: FAIL (the compiler's builtins/ files, found through an -I of its own directory, were taken for the program's)"; ok=0; }; \
	mkdir -p "$$tmp/fpm/lib"; fr=$$(cd "$$tmp/fpm" && pwd -P); \
	printf 'module FpmH\n  def self.mk = proc { |x| x * 2 }\n  def self.at = [__FILE__, __dir__]\n  def self.boom = raise(ArgumentError, "b")\n  def self.old = warn("w", uplevel: 0)\nend\n' > "$$fr/lib/fpm_h.rb"; \
	printf 'require_relative "lib/fpm_h"\np FpmH.mk.call(2), FpmH.at.size, (FpmH.boom rescue 1)\nFpmH.old\nwarn("m", uplevel: 0)\n' > "$$fr/main.rb"; \
	$(SPINEL) --debug "$$fr/main.rb" -c -o "$$tmp/fpm0.c" >/dev/null 2>&1 && grep -qF "$$fr" "$$tmp/fpm0.c" || \
	  { echo "cli-opts-test: FAIL (the C of a program with a required file named no directory of it; the next check proves nothing)"; ok=0; }; \
	$(SPINEL) --debug --file-prefix-map "$$fr=/src" "$$fr/main.rb" -c -o "$$tmp/fpm1.c" >/dev/null 2>&1 && \
	  ! grep -qF "$$fr" "$$tmp/fpm1.c" && grep -qF '"/src/lib/fpm_h.rb"' "$$tmp/fpm1.c" || \
	  { echo "cli-opts-test: FAIL (--file-prefix-map left a path under OLD in the C)"; grep -nF "$$fr" "$$tmp/fpm1.c" | sed -n 1,3p; ok=0; }; \
	$(SPINEL) --file-prefix-map "$$fr=/src" "$$fr/main.rb" -o "$$tmp/fpm1" >/dev/null 2>&1 && \
	  [ "$$("$$tmp/fpm1" 2>&1 >/dev/null)" = "$$(printf '/src/lib/fpm_h.rb:5: warning: w\n/src/main.rb:4: warning: m')" ] || \
	  { echo "cli-opts-test: FAIL (warn(uplevel: 0) under --file-prefix-map printed another location)"; "$$tmp/fpm1" 2>&1 | sed -n 1,5p; ok=0; }; \
	if $(SPINEL) --file-prefix-map=noequals "$$fr/main.rb" -c -o "$$tmp/fpm2.c" >/dev/null 2>&1; then \
	  echo "cli-opts-test: FAIL (--file-prefix-map without OLD=NEW was accepted)"; ok=0; fi; \
	for d in a bbbbbbbb; do mkdir -p "$$tmp/fpmr/$$d/p"; \
	  printf 'require "date"\nrequire_relative "h"\np Date.new(2024, 1, 2).to_s, __FILE__, __dir__, H.at, proc {}.source_location\n' > "$$tmp/fpmr/$$d/p/main.rb"; \
	  printf 'module H\n  def self.at = [__FILE__, __LINE__]\nend\n' > "$$tmp/fpmr/$$d/p/h.rb"; done; \
	fra=$$(cd "$$tmp/fpmr/a/p" && pwd -P); frb=$$(cd "$$tmp/fpmr/bbbbbbbb/p" && pwd -P); \
	for g in "" --debug; do \
	  for d in a b; do if [ $$d = a ] ; then r=$$fra; else r=$$frb; fi; \
	    (cd "$$r" && $(CURDIR)/$(SPINEL) $$g --file-prefix-map "$$r=/src" --file-prefix-map "$(CURDIR)=/spinel" "$$r/main.rb" -c -o "$$tmp/fpmr/$$d.c" >/dev/null 2>&1 && \
	     $(CURDIR)/$(SPINEL) $$g --file-prefix-map "$$r=/src" --file-prefix-map "$(CURDIR)=/spinel" "$$r/main.rb" -o "$$tmp/fpmr/$$d.bin" >/dev/null 2>&1); done; \
	  cmp -s "$$tmp/fpmr/a.c" "$$tmp/fpmr/b.c" && ! grep -qF "$(CURDIR)" "$$tmp/fpmr/a.c" || \
	    { echo "cli-opts-test: FAIL (the C of a program in two directories under --file-prefix-map $$g differs, or has a path under OLD)"; ok=0; }; \
	  if [ "$$(uname -s)" = Darwin ]; then [ -x "$$tmp/fpmr/a.bin" ] && [ -x "$$tmp/fpmr/b.bin" ]; \
	  else cmp -s "$$tmp/fpmr/a.bin" "$$tmp/fpmr/b.bin" && ! grep -qF "$$tmp" "$$tmp/fpmr/a.bin"; fi || \
	    { echo "cli-opts-test: FAIL (a program built from two directories under --file-prefix-map $$g gave other bytes, or a path under OLD)"; ok=0; }; done; \
	mkdir -p "$$tmp/vgem/lib/vgem"; root=$$(cd "$$tmp/vgem" && pwd -P); \
	printf 'a\000b' > "$$root/data"; echo old > "$$root/live"; \
	printf 'module VGem\n  TEXT = File.read(File.expand_path("../../data", __dir__))\nend\n' > "$$root/lib/vgem/text.rb"; \
	printf 'require_relative "vgem/text"\nmodule VGem\n  DATA = File.binread(File.expand_path("../data", __dir__))\n  LIVE = File.read(File.expand_path("../live", __dir__)).strip\nend\n' > "$$root/lib/vgem.rb"; \
	printf 'require "vgem"\nputs VGem::TEXT.bytesize, VGem::DATA.unpack1("H*"), VGem::DATA.encoding, VGem::LIVE\nputs File.read(File.expand_path("data", __dir__))\n' > "$$root/main.rb"; \
	printf '#<SPINEL_SOURCE>%s:1\nputs File.read("%s")\n' "$$root/lib/vgem.rb" "$$root/data" >> "$$root/main.rb"; \
	$(SPINEL) --embed-file="$$root/data" -I "$$root/lib" "$$root/main.rb" -o "$$tmp/snapshot" >"$$tmp/snapshot.out" 2>&1 && \
	  echo new > "$$root/live" && echo changed > "$$root/data" && \
	  [ "$$("$$tmp/snapshot" | tr '\n' ' ')" = "3 610062 ASCII-8BIT new changed changed " ] || \
	  { echo "cli-opts-test: FAIL (--embed-file must affect only the selected library read)"; sed -n 1,3p "$$tmp/snapshot.out"; ok=0; }; \
	mkdir -p "$$tmp/vgem2/lib"; root2=$$(cd "$$tmp/vgem2" && pwd -P); \
	echo one > "$$root2/one"; echo two > "$$root2/two"; echo info > "$$root2/info"; echo spare > "$$root2/spare"; \
	printf 'module VGem2\n  ONE = File.read(File.expand_path("../one", __dir__))\n  INFO = File.read(File.expand_path("../info", __dir__))\n  TWO = File.read("%s/two")\nend\n' "$$root2" > "$$root2/lib/vgem2.rb"; \
	printf 'require "vgem2"\nputs VGem2::ONE, VGem2::INFO, VGem2::TWO\n' > "$$root2/main.rb"; \
	$(SPINEL) --embed-file="$$root2/one" --embed-file="$$root2/two" --embed-file="$$root2/spare" -I "$$root2/lib" "$$root2/main.rb" -o "$$tmp/snapshot2" >"$$tmp/snapshot2.out" 2>&1 && \
	  echo changed > "$$root2/one" && echo changed > "$$root2/two" && echo changed > "$$root2/info" && \
	  [ "$$("$$tmp/snapshot2" | tr '\n' ' ')" = "one changed two " ] && \
	  grep -qxF "spinel: warning: $$root2/lib/vgem2.rb:3 reads $$root2/info at run time; --embed-file=$$root2/info would embed it" "$$tmp/snapshot2.out" && \
	  grep -qxF "spinel: warning: --embed-file=$$root2/spare: no whole-file read in a required library names it; it is not embedded" "$$tmp/snapshot2.out" && \
	  [ "$$(grep -c 'warning:.*embed' "$$tmp/snapshot2.out")" = 2 ] || \
	  { echo "cli-opts-test: FAIL (--embed-file given several times, or its warnings of an unselected read and an unused file)"; sed -n 1,5p "$$tmp/snapshot2.out"; ok=0; }; \
	$(SPINEL) -I "$$root2/lib" "$$root2/main.rb" -o "$$tmp/snapshot3" >"$$tmp/snapshot3.out" 2>&1 && \
	  ! grep -q 'warning:.*embed' "$$tmp/snapshot3.out" || \
	  { echo "cli-opts-test: FAIL (a build without --embed-file must not warn of the reads it could embed)"; sed -n 1,3p "$$tmp/snapshot3.out"; ok=0; }; \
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
	printf 'require "fileutils"\nputs FileUtils.chown(ARGV[0], ARGV[1], []).inspect\n' > "$$tmp/fuc.rb"; \
	$(SPINEL) --strict-require "$$tmp/fuc.rb" -o "$$tmp/fuc" >"$$tmp/fuc.out" 2>&1 && [ "$$("$$tmp/fuc")" = "[]" ] || \
	  { echo "cli-opts-test: FAIL (--strict-require refused FileUtils.chown, whose lookup of a name is etc's C)"; sed -n 1,3p "$$tmp/fuc.out"; ok=0; }; \
	incs=""; i=0; while [ $$i -lt 70 ]; do mkdir -p "$$tmp/roots/r$$i"; incs="$$incs -I $$tmp/roots/r$$i"; i=$$((i + 1)); done; \
	echo 'puts "deep root"' > "$$tmp/roots/r69/deep_root.rb"; echo 'require "deep_root"' > "$$tmp/dr.rb"; \
	$(SPINEL) $$incs "$$tmp/dr.rb" -o "$$tmp/dr" >"$$tmp/dr.out" 2>&1 && [ "$$("$$tmp/dr")" = "deep root" ] || \
	  { echo "cli-opts-test: FAIL (an -I root past the 64th was dropped)"; sed -n 1,3p "$$tmp/dr.out"; ok=0; }; \
	for f in "" --emit-rbs --emit-types --emit-symbol-map; do \
	  cp "$$tmp/p.rb" "$$tmp/src.rb"; \
	  if $(SPINEL) "$$tmp/src.rb" $$f -o "$$tmp/src.rb" >"$$tmp/src.out" 2>&1; then \
	    echo "cli-opts-test: FAIL (-o naming the source was taken$${f:+ with $$f})"; ok=0; fi; \
	  cmp -s "$$tmp/p.rb" "$$tmp/src.rb" && grep -q "would overwrite source '$$tmp/src.rb'" "$$tmp/src.out" || \
	    { echo "cli-opts-test: FAIL (-o naming the source wrote over it$${f:+ with $$f})"; ok=0; }; \
	done; \
	printf 'puts "hello"\n' > "$$tmp/hello.rb"; printf 'puts "ab".crypt("ab")\n' > "$$tmp/crypt.rb"; \
	if $(SPINEL) "$$tmp/hello.rb" --print-build 2>&1 | grep -q -- "-lcrypt"; then \
	  echo "cli-opts-test: FAIL (a program without String#crypt links libcrypt)"; ok=0; fi; \
	if [ "$$(uname)" = Linux ] && ! $(SPINEL) "$$tmp/crypt.rb" --print-build 2>&1 | grep -q -- "-lcrypt"; then \
	  echo "cli-opts-test: FAIL (String#crypt does not link libcrypt)"; ok=0; fi; \
	strip_flag="-Wl,-s"; if [ "$$(uname)" = Darwin ]; then strip_flag="-Wl,-S -Wl,-x"; fi; \
	: > "$$tmp/ccwrap.args"; \
	$(SPINEL) --cc="$$tmp/ccwrap" "$$tmp/hello.rb" -o "$$tmp/rel" >"$$tmp/rel.out" 2>&1 && \
	  grep -qF -- "$$strip_flag" "$$tmp/ccwrap.args" && [ "$$("$$tmp/rel")" = "hello" ] || \
	  { echo "cli-opts-test: FAIL (default release build did not strip symbols)"; cat "$$tmp/ccwrap.args"; ok=0; }; \
	for f in --debug -g --profile; do \
	  : > "$$tmp/ccwrap.args"; \
	  $(SPINEL) "$$f" --cc="$$tmp/ccwrap" "$$tmp/hello.rb" -o "$$tmp/unstrip" >"$$tmp/rel.out" 2>&1 || \
	    { echo "cli-opts-test: FAIL ($$f build failed)"; sed -n 1,3p "$$tmp/rel.out"; ok=0; continue; }; \
	  for sf in $$strip_flag; do \
	    if tr ' ' '\n' < "$$tmp/ccwrap.args" | grep -qxF -- "$$sf"; then \
	      echo "cli-opts-test: FAIL ($$f build should stay unstripped: found $$sf)"; cat "$$tmp/ccwrap.args"; ok=0; break; \
	    fi; \
	  done; \
	done; \
	: > "$$tmp/ccwrap.args"; \
	$(SPINEL) --cc="$$tmp/ccwrap '-g'" "$$tmp/hello.rb" -o "$$tmp/unstrip_q" >"$$tmp/rel.out" 2>&1 || \
	  { echo "cli-opts-test: FAIL (quoted --cc '-g' build failed)"; sed -n 1,3p "$$tmp/rel.out"; ok=0; }; \
	for sf in $$strip_flag; do \
	  if tr ' ' '\n' < "$$tmp/ccwrap.args" | grep -qxF -- "$$sf"; then \
	    echo "cli-opts-test: FAIL (quoted --cc '-g' should stay unstripped: found $$sf)"; cat "$$tmp/ccwrap.args"; ok=0; break; \
	  fi; \
	done; \
	$(SPINEL) --cc="$$tmp/ccwrap" --write-pch -e '' >"$$tmp/pch.out" 2>&1 || \
	  { echo "cli-opts-test: FAIL (--write-pch failed)"; sed -n 1,3p "$$tmp/pch.out"; ok=0; }; \
	pchd=$$(dirname "$$(grep -lF -- "$$tmp/ccwrap" lib/pch/*/flags 2>/dev/null | head -1)"); \
	: > "$$tmp/ccwrap.args"; \
	$(SPINEL) --cc="$$tmp/ccwrap" "$$tmp/hello.rb" -o "$$tmp/pchbin" >"$$tmp/pch.out" 2>&1 && \
	  [ "$$("$$tmp/pchbin")" = "hello" ] && grep -qF -- "$$pchd" "$$tmp/ccwrap.args" || \
	  { echo "cli-opts-test: FAIL (a build whose flags have a PCH in lib/pch did not compile against it)"; cat "$$tmp/ccwrap.args"; ok=0; }; \
	: > "$$tmp/ccwrap.args"; \
	$(SPINEL) --cc="$$tmp/ccwrap" test/reopened_builtin_class_identity.rb -o "$$tmp/reopen" >"$$tmp/pch.out" 2>&1 && \
	  grep -qF -- "$$pchd/reopen" "$$tmp/ccwrap.args" && \
	  [ "$$(grep -cF -- "-o $$tmp/reopen" "$$tmp/ccwrap.args")" = 1 ] && "$$tmp/reopen" > "$$tmp/reopen.out" && \
	  cmp -s "$$tmp/reopen.out" test/reopened_builtin_class_identity.rb.expected || \
	  { echo "cli-opts-test: FAIL (reopened builtin class identity with PCH)"; cat "$$tmp/ccwrap.args"; ok=0; }; \
	for g in "$$pchd"/*/spinel_rt.h.gch; do echo broken > "$$g"; done; \
	$(SPINEL) --cc="$$tmp/ccwrap" "$$tmp/hello.rb" -o "$$tmp/pchbin2" 2>"$$tmp/pch.err" >/dev/null && \
	  [ "$$("$$tmp/pchbin2")" = "hello" ] && ! grep -qvF -- ' -> ' "$$tmp/pch.err" || \
	  { echo "cli-opts-test: FAIL (a build did not fall back quietly from a PCH the compiler refuses)"; sed -n 1,3p "$$tmp/pch.err"; ok=0; }; \
	case "$$pchd" in lib/pch/?*) rm -r "$$pchd";; esac; \
	printf 'module F; ffi_cflags "-g"; end\nputs "hello"\n' > "$$tmp/ffig.rb"; \
	: > "$$tmp/ccwrap.args"; \
	$(SPINEL) --cc="$$tmp/ccwrap" "$$tmp/ffig.rb" -o "$$tmp/unstrip_ffi" >"$$tmp/rel.out" 2>&1 || \
	  { echo "cli-opts-test: FAIL (ffi_cflags -g build failed)"; sed -n 1,3p "$$tmp/rel.out"; ok=0; }; \
	for sf in $$strip_flag; do \
	  if tr ' ' '\n' < "$$tmp/ccwrap.args" | grep -qxF -- "$$sf"; then \
	    echo "cli-opts-test: FAIL (ffi_cflags -g should stay unstripped: found $$sf)"; cat "$$tmp/ccwrap.args"; ok=0; break; \
	  fi; \
	done; \
	if $(SPINEL) "$$tmp/hello.rb" --print-build 2>&1 | grep -qE -- '-Wl,-(s|x|S|no_exported_symbols)'; then \
	  echo "cli-opts-test: FAIL (--print-build leaked host strip flags)"; ok=0; fi; \
	for f in "--emit-rbs --emit-types" "--emit-types --emit-symbol-map" "--emit-symbol-map --emit-rbs"; do \
	  if $(SPINEL) "$$tmp/p.rb" $$f -o "$$tmp/both.out" >"$$tmp/both.err" 2>&1; then \
	    echo "cli-opts-test: FAIL ($$f was taken as one of them)"; ok=0; fi; \
	  [ ! -e "$$tmp/both.out" ] && grep -q 'cannot be combined' "$$tmp/both.err" || \
	    { echo "cli-opts-test: FAIL ($$f wrote a file or refused without saying why)"; ok=0; }; \
	done; \
	rm -rf "$$tmp"; \
	[ $$ok = 1 ] && echo "cli-opts-test: pass" || exit 1

# A program that also links mruby (libmruby.a) gets mruby's own mrb_malloc,
# mrb_str_new, ... The regexp engine must not define those names. If it does,
# the link fails (GNU ld), or the engine calls mruby's copy and crashes (ld64).
# test/link-names/foreign_mrb.c defines the names and aborts if one is called.
# A class nothing names keeps none of its methods (#10592): each program in
# test/reach lists the functions its C must not mention (`# absent:`) and
# the ones it must (`# present:`), and runs to its .expected.
# What a package's unreached methods leave out of the analysis is the same
# whether the program is named from the current directory or by its whole
# path: the C is one.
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
	t=test/range_percent_date_boxed.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/rel.c" >"$$tmp/b.out" 2>&1 && \
	   $(SPINEL) "$(CURDIR)/$$t" -c --no-line-map -o "$$tmp/abs.c" >"$$tmp/b.out" 2>&1; then \
	  sed 's#$(CURDIR)/##g' "$$tmp/rel.c" >"$$tmp/rel1.c"; sed 's#$(CURDIR)/##g' "$$tmp/abs.c" >"$$tmp/abs1.c"; \
	  cmp "$$tmp/rel1.c" "$$tmp/abs1.c" || { echo "reach-test: FAIL ($$t: the C depends on how the file is named)"; ok=0; }; \
	else echo "reach-test: FAIL ($$t: no C)"; sed -n 1,5p "$$tmp/b.out"; ok=0; fi; \
	rm -rf "$$tmp"; \
	[ $$ok = 1 ] && echo "reach-test: pass" || exit 1

link-names-test: $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB)
	@ok=1; tmp=$$(mktemp -d /tmp/spinel-linknames.XXXXXX); t=test/link-names/regexp_program.rb; \
	for a in $(SP_RT_LIB) $(SP_RT_MT_LIB); do \
	  s=$$(nm -gP "$$a") || { echo "link-names-test: FAIL (nm could not read $$a)"; ok=0; continue; }; \
	  n=$$(echo "$$s" | awk '$$1 ~ /^_?mrb_/ && $$2 != "U" { print $$1 }' | sort -u); \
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

# builtins/process_detach.rb starts a Thread, so the program links the threaded
# runtime: it comes in for Process.detach, or for what may reach it through
# Process by a name only the run knows, not for a method of the program's own
# named detach (or pid) beside a computed send on a run-time constant. The C
# goes in build/, read for the marker.
.PHONY: detach-splice-test
detach-splice-test: $(SPINEL)
	@ok=1; mkdir -p build/detach-splice; \
	if ! $(SPINEL) test/detach-splice/own_detach.rb -c --no-line-map -o build/detach-splice/own.c >build/detach-splice/own.out 2>&1; then \
	  echo "detach-splice-test: FAIL (own_detach.rb: no C)"; sed -n 1,5p build/detach-splice/own.out; ok=0; \
	elif grep -q 'SPINEL_USES_THREADS' build/detach-splice/own.c; then \
	  echo "detach-splice-test: FAIL (a method named detach brought in Process.detach and its Thread)"; ok=0; fi; \
	if ! $(SPINEL) test/detach-splice/process_detach.rb -c --no-line-map -o build/detach-splice/pd.c >build/detach-splice/pd.out 2>&1; then \
	  echo "detach-splice-test: FAIL (process_detach.rb: no C)"; sed -n 1,5p build/detach-splice/pd.out; ok=0; \
	elif ! grep -q 'SPINEL_USES_THREADS' build/detach-splice/pd.c; then \
	  echo "detach-splice-test: FAIL (Process.detach did not bring in its Thread)"; ok=0; fi; \
	[ $$ok = 1 ] && echo "detach-splice-test: pass" || exit 1

# A program that requires openssl and calls nothing of its libssl half
# (packages/openssl/sp_openssl_ssl.c, OpenSSL::NativeTLS) links neither that
# object nor libssl; one that makes a TLS context links both. Read off the
# markers of the C, then off the built program's own library list. An
# OpenSSL linked in as archives (a static-only install, which the probe
# accepts) is in no library list: there, a program with neither libssl nor
# libcrypto among its libraries has its libssl half by the markers alone.
# A list that ldd or otool fails to make is a failure, not an empty list,
# and a list without the C library in it is no list of libraries at all.
.PHONY: openssl-link-test
openssl-link-test: $(SPINEL) $(SP_RT_LIB) $(filter packages/openssl/%,$(BUNDLED_NATIVE_OBJS))
ifeq ($(OPENSSL_AVAILABLE),yes)
	@ok=1; tmp=$$(mktemp -d /tmp/spinel-openssl-link.XXXXXX); \
	if command -v otool >/dev/null 2>&1; then libs="otool -L"; else libs="ldd"; fi; \
	for n in digest_only tls_context; do \
	  t=test/openssl-link/$$n.rb; \
	  if ! $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/$$n.c" >"$$tmp/b.out" 2>&1; then \
	    echo "openssl-link-test: FAIL ($$t: no C)"; sed -n 1,5p "$$tmp/b.out"; ok=0; continue; fi; \
	  grep -q '^/\* SPINEL_LINK: -lcrypto \*/$$' "$$tmp/$$n.c" || { echo "openssl-link-test: FAIL ($$t: no -lcrypto)"; ok=0; }; \
	  ssl=0; grep -q '^/\* SPINEL_LINK: -lssl \*/$$' "$$tmp/$$n.c" && ssl=1; \
	  obj=0; grep -q '^/\* SPINEL_LINK_OBJ: packages/openssl/sp_openssl_ssl.o \*/$$' "$$tmp/$$n.c" && obj=1; \
	  want=0; [ $$n = tls_context ] && want=1; \
	  [ $$ssl = $$want ] && [ $$obj = $$want ] || { echo "openssl-link-test: FAIL ($$t: -lssl $$ssl, the libssl half $$obj, wanted $$want)"; ok=0; }; \
	  if $(SPINEL) "$$t" -o "$$tmp/$$n" >"$$tmp/b.out" 2>&1 && "$$tmp/$$n" >"$$tmp/r.out" 2>&1 && cmp -s "$$tmp/r.out" "$$t.expected"; then \
	    if $$libs "$$tmp/$$n" >"$$tmp/libs.out" 2>&1 && grep -q 'libc\.\|libSystem' "$$tmp/libs.out"; then \
	      got=0; grep -q 'libssl' "$$tmp/libs.out" && got=1; \
	      [ $$want = 1 ] && [ $$got = 0 ] && ! grep -q 'libcrypto' "$$tmp/libs.out" && got=1; \
	      [ $$got = $$want ] || { echo "openssl-link-test: FAIL ($$t: the program's libraries have libssl $$got, wanted $$want)"; ok=0; }; \
	    else echo "openssl-link-test: FAIL ($$t: $$libs did not list the program's libraries, or listed no C library)"; sed -n 1,5p "$$tmp/libs.out"; ok=0; fi; \
	  else echo "openssl-link-test: FAIL ($$t did not build or printed other output)"; sed -n 1,5p "$$tmp/b.out" "$$tmp/r.out"; ok=0; fi; \
	done; \
	rm -rf "$$tmp"; \
	[ $$ok = 1 ] && echo "openssl-link-test: pass" || exit 1
else
	@echo "openssl-link-test: skipped (no OpenSSL)"
endif

# A --link archive goes after every object of the link, the --link objects
# given after it and the package objects, which may call into it (a static
# libcrypto.a for the openssl package's object): test/link-order/use.o calls
# into libdemo.a, named first.
.PHONY: link-order-test
link-order-test: $(SPINEL) $(SP_RT_LIB) packages/json/sp_json.o
	@ok=1; tmp=$$(mktemp -d /tmp/spinel-link-order.XXXXXX); t=test/link-order/archive_after_objects.rb; \
	$(CC) -c test/link-order/use.c -o "$$tmp/use.o" && $(CC) -c test/link-order/demo.c -o "$$tmp/demo.o" && \
	  ar rcs "$$tmp/libdemo.a" "$$tmp/demo.o" || ok=0; \
	order=$$($(SPINEL) "$$t" --link "$$tmp/libdemo.a" --link "$$tmp/use.o" --print-build 2>/dev/null | sed -n 's/^link //p' | sed 's|.*/||' | tr '\n' ' '); \
	case "$$order" in "use.o sp_json.o libdemo.a "|"use.o sp_json_mt.o libdemo.a ") ;; \
	  *) echo "link-order-test: FAIL (link order: $$order)"; ok=0;; esac; \
	if $(SPINEL) "$$t" --link "$$tmp/libdemo.a" --link "$$tmp/use.o" -o "$$tmp/p" >"$$tmp/b.out" 2>&1 && \
	   "$$tmp/p" >"$$tmp/r.out" 2>&1 && cmp -s "$$tmp/r.out" "$$t.expected"; then :; \
	else echo "link-order-test: FAIL (the program did not link or printed other output)"; sed -n 1,5p "$$tmp/b.out" "$$tmp/r.out"; ok=0; fi; \
	rm -rf "$$tmp"; \
	[ $$ok = 1 ] && echo "link-order-test: pass" || exit 1

reject-test: $(SPINEL)
	@ok=1; tmp=$$(mktemp -d /tmp/spinel-reject.XXXXXX); \
	t=test/reject/string_split_local_each_rescue_modifier_retry.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/r.c" >"$$tmp/r.out" 2>&1; then \
	  echo "reject-test: FAIL (string_split_local_each_rescue_modifier_retry compiled)"; ok=0; \
	else grep -q "unsupported retry (outside rescue)" "$$tmp/r.out" || \
	  { echo "reject-test: FAIL (string_split_local_each_rescue_modifier_retry rejected without saying why)"; head -5 "$$tmp/r.out"; ok=0; }; fi; \
	t=test/reject/ffi_struct_header_path.rb; \
	if $(SPINEL) "$$t" -c -o "$$tmp/r.c" >"$$tmp/r.out" 2>&1 || ! grep -q 'relative C header' "$$tmp/r.out"; then \
	  echo "reject-test: FAIL (ffi_struct header path)"; head -5 "$$tmp/r.out"; ok=0; fi; \
	t=test/reject/ffi_struct_header_type.rb; \
	if $(SPINEL) "$$t" -o "$$tmp/fsh" >"$$tmp/r.out" 2>&1 || ! grep -q 'ffi_struct div_t.rem type mismatch' "$$tmp/r.out"; then \
	  echo "reject-test: FAIL (ffi_struct field mismatch)"; head -5 "$$tmp/r.out"; ok=0; fi; \
	t=test/reject/nilable_integer_aset_in_masgn.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/r.c" >"$$tmp/r.out" 2>&1; then \
	  echo "reject-test: FAIL (nilable_integer_aset_in_masgn compiled)"; ok=0; \
	else grep -q "unsupported multiple assignment index target non-array/hash" "$$tmp/r.out" || \
	  { echo "reject-test: FAIL (nilable_integer_aset_in_masgn rejected without saying why)"; head -5 "$$tmp/r.out"; ok=0; }; fi; \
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
	t=test/reject/lastline_singleton_uncalled_method_write.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/r.c" >"$$tmp/r.out" 2>&1; then \
	  echo "reject-test: FAIL (a def \$$_.m beside an uncalled method's \$$_ write compiled)"; ok=0; \
	else grep -q "singleton method on a receiver spinel cannot trace to one" "$$tmp/r.out" || \
	  { echo "reject-test: FAIL (rejected without saying why)"; sed -n 1,5p "$$tmp/r.out"; ok=0; }; fi; \
	t=test/reject/redo_unlabeled_iterator.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/rui.c" >"$$tmp/rui.out" 2>&1; then \
	  echo "reject-test: FAIL (a redo with no label for it compiled)"; ok=0; \
	else grep -q "redo in this block" "$$tmp/rui.out" || \
	  { echo "reject-test: FAIL (a redo with no label rejected without saying why)"; sed -n 1,5p "$$tmp/rui.out"; ok=0; }; fi; \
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
	for t in $(shell grep -l '^\# spinel: reject-last-keyword$$' test/reject/*.rb); do \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/kwlast.c" >"$$tmp/kwlast.out" 2>&1; then \
	  echo "reject-test: FAIL (a final splat carrying a String variable compiled: $$t)"; ok=0; \
	else grep -q 'splatted Hash literal' "$$tmp/kwlast.out" || \
	  { echo "reject-test: FAIL (a final splat rejected without saying why: $$t)"; sed -n 1,5p "$$tmp/kwlast.out"; ok=0; }; fi; \
	done; \
	t=test/reject/toplevel_include_yield_ivar_target.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/tiv.c" >"$$tmp/tiv.out" 2>&1; then \
	  echo "reject-test: FAIL (an included method assigning an ivar beside a call as multiple-assignment targets compiled)"; ok=0; \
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
	for t in test/reject/load_path_alias.rb test/reject/load_path_alias_from.rb; do \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/la.c" >"$$tmp/la.out" 2>&1; then \
	  echo "reject-test: FAIL ($$t: an alias between \$$LOAD_PATH and the program's own global compiled)"; ok=0; \
	else grep -q "names the runtime's own Array" "$$tmp/la.out" || \
	  { echo "reject-test: FAIL ($$t: an alias of \$$LOAD_PATH refused without saying why)"; sed -n 1,5p "$$tmp/la.out"; ok=0; }; fi; \
	done; \
	for t in test/reject/macro_*.rb; do \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/mc.c" >"$$tmp/mc.out" 2>&1; then \
	  echo "reject-test: FAIL ($$t: a macro over state or a name it cannot compute was expanded)"; ok=0; \
	else pat="unsupported send with a runtime method name|unsupported .*CallNode .(module_eval|class_eval|const_set).|(module_eval|class_eval) of a String is supported only|no class is seen to define it at compile time"; \
	  grep -q '^# spinel: reject-define-method-name$$' "$$t" && pat="define_method with a non-literal name|define_method in a method body is supported only"; \
	  grep -qE "$$pat" "$$tmp/mc.out" || \
	  { echo "reject-test: FAIL ($$t: refused without saying why)"; sed -n 1,5p "$$tmp/mc.out"; ok=0; }; fi; \
	done; \
	for t in test/reject/class_eval_static_*.rb; do \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/ce.c" >"$$tmp/ce.out" 2>&1; then \
	  echo "reject-test: FAIL ($$t: a class_eval string that reads differently spliced was grafted)"; ok=0; \
	else grep -qE "unsupported .*CallNode .class_eval.|class_eval of a String is supported only" "$$tmp/ce.out" || \
	  { echo "reject-test: FAIL ($$t: refused without saying why)"; sed -n 1,5p "$$tmp/ce.out"; ok=0; }; fi; \
	done; \
	t=test/reject/def_delegators_splat.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/dd.c" >"$$tmp/dd.out" 2>&1; then \
	  echo "reject-test: FAIL (a def_delegators the parser could not rewrite compiled)"; ok=0; \
	else grep -q "def_delegators with arguments other than a literal symbol list" "$$tmp/dd.out" || \
	  { echo "reject-test: FAIL (a def_delegators refused without saying why)"; sed -n 1,5p "$$tmp/dd.out"; ok=0; }; fi; \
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
	else grep -q "Hasher.method(:hexdigest) is not supported: a Method object of a package's native function" "$$tmp/mn.out" || \
	  { echo "reject-test: FAIL (a Method of a package native_func refused without saying why)"; sed -n 1,5p "$$tmp/mn.out"; ok=0; }; fi; \
	for spec in "native_slot:instance variable write to a receiver without a writable slot"; do \
	  t=test/reject/object_method_ivar_$${spec%%:*}.rb; why=$${spec#*:}; \
	  if $(SPINEL) "$$t" -c -o "$$tmp/ivp.c" >"$$tmp/ivp.out" 2>&1; then \
	    echo "reject-test: FAIL ($$t compiled)"; ok=0; \
	  else grep -qF "unsupported $$why" "$$tmp/ivp.out" || \
	    { echo "reject-test: FAIL ($$t refused without saying why)"; cat "$$tmp/ivp.out"; ok=0; }; fi; \
	done; \
	t=test/reject/bare_const_unreachable_const_missing.rb; \
	if $(SPINEL) "$$t" -c --no-line-map -o "$$tmp/bcn.c" >"$$tmp/bcn.out" 2>&1; then \
	  echo "reject-test: FAIL (an unreachable bare constant compiled beside a const_missing that would take the miss)"; ok=0; \
	else grep -q "a const_missing for the bare constant X is not supported here: the program defines it only as A::X" "$$tmp/bcn.out" || \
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
	else grep -qF "FlipFlopNode at $$t:5:8" "$$tmp/unk.out" || \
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
GC_STRESS_TESTS = $(call rb_grep,-l '^\# spinel: gc-stress$$',test)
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
	  SPINEL_TEST_CC='$(SPINEL_TEST_CC)' xargs -P $(NPROC) -n 1 sh tools/gc_stress_one.sh $(SPINEL) $(SPINEL_TIMEOUT) > "$$tmp/runs" 2>&1 || ok=0; \
	cat "$$tmp/runs"; \
	rm -rf "$$tmp"; \
	if [ $$ok -eq 1 ]; then echo "gc-stress-test: pass"; else exit 1; fi

# --gc=none: the program answers as with the collector, and the collector
# (sp_gc_collect and what only it reaches) is not in the binary. A method's
# $~ frames unwind without the root stack, which --gc=none leaves alone.
# The program answers as with the collector, and the binary holds neither
# the collector nor the bookkeeping only a collection reads: the root
# stack's slow push, the write barrier's slow path and the mark (#10699).
gc-none-test: $(SPINEL) $(SP_RT_NOGC_LIB) $(SPINEL_TIMEOUT)
	@tmp=$$(mktemp -d /tmp/spinel-gcnone.XXXXXX); ok=1; \
	$(SPINEL) --gc=none test/gc_none_alloc.rb -c --no-line-map -o "$$tmp/t.c" >"$$tmp/cc.out" 2>&1 || { echo "gc-none-test: FAIL (emit-c)"; tail -5 "$$tmp/cc.out"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  for s in sp_mark_user_globals sp_gc_mark_globals_hook sp_dsym_mark; do \
	    grep -qw "$$s" "$$tmp/t.c" && { echo "gc-none-test: FAIL ($$s is still in the C)"; ok=0; }; \
	  done; \
	fi; \
	$(SPINEL) --gc=none --profile test/gc_none_alloc.rb -o "$$tmp/t" >"$$tmp/cc.out" 2>&1 || { echo "gc-none-test: FAIL (compile)"; tail -5 "$$tmp/cc.out"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  $(TIMEOUT60) "$$tmp/t" > "$$tmp/out" 2>&1; cmp -s "$$tmp/out" test/gc_none_alloc.rb.expected || { echo "gc-none-test: FAIL (output)"; diff test/gc_none_alloc.rb.expected "$$tmp/out" | head -5; ok=0; }; \
	  if command -v nm >/dev/null 2>&1; then \
	    for s in sp_gc_collect sp_gc_mark sp_gc_root_push_slow sp_gc_wb_slow sp_gc_pin_remembered_slow; do \
	      nm "$$tmp/t" | grep -q " $$s$$" && { echo "gc-none-test: FAIL ($$s is still linked)"; ok=0; }; \
	    done; \
	  fi; \
	fi; \
	printf 'X = "hello"\nputs X\nputs 1000000000000000000000000000000\n' > "$$tmp/g.rb"; \
	$(SPINEL) --gc=none "$$tmp/g.rb" -c --no-line-map -o "$$tmp/g.c" >"$$tmp/cc.out" 2>&1 || { echo "gc-none-test: FAIL (const+bignum emit-c)"; tail -5 "$$tmp/cc.out"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  for s in sp_mark_user_globals sp_gc_mark_globals_hook; do \
	    grep -qw "$$s" "$$tmp/g.c" && { echo "gc-none-test: FAIL (const+bignum: $$s is still in the C)"; ok=0; }; \
	  done; \
	  $(SPINEL) --gc=none "$$tmp/g.rb" -o "$$tmp/g" >"$$tmp/cc.out" 2>&1 || { echo "gc-none-test: FAIL (const+bignum compile)"; tail -5 "$$tmp/cc.out"; ok=0; }; \
	  if [ $$ok -eq 1 ]; then \
	    printf 'hello\n1000000000000000000000000000000\n' > "$$tmp/g.expected"; \
	    if ! $(TIMEOUT60) "$$tmp/g" > "$$tmp/g.out" 2>&1; then \
	      echo "gc-none-test: FAIL (const+bignum run)"; cat "$$tmp/g.out"; ok=0; \
	    elif ! cmp -s "$$tmp/g.out" "$$tmp/g.expected"; then \
	      echo "gc-none-test: FAIL (const+bignum output)"; diff -u "$$tmp/g.expected" "$$tmp/g.out"; ok=0; \
	    fi; \
	  fi; \
	fi; \
	for t in test/match_frame_raise_unwind.rb; do \
	  $(SPINEL) --gc=none "$$t" -o "$$tmp/m" >"$$tmp/cc.out" 2>&1 || { echo "gc-none-test: FAIL ($$t compile)"; tail -5 "$$tmp/cc.out"; ok=0; continue; }; \
	  if ! $(TIMEOUT60) "$$tmp/m" > "$$tmp/m.out" 2>&1; then \
	    echo "gc-none-test: FAIL ($$t run)"; tail -5 "$$tmp/m.out"; ok=0; \
	  elif ! cmp -s "$$tmp/m.out" "$$t.expected"; then \
	    echo "gc-none-test: FAIL ($$t output)"; diff "$$t.expected" "$$tmp/m.out" | head -5; ok=0; \
	  fi; \
	done; \
	rm -rf "$$tmp"; if [ $$ok -eq 1 ]; then echo "gc-none-test: pass"; else exit 1; fi

# Small-target switches (32-bit MCUs, where the runtime's flash and static RAM
# are the budget). --no-bigint: a loop accumulator stays Integer and raises on
# overflow, nothing in the binary is the bigint runtime, a literal that can
# only be a Bignum is refused at its line, and the switch refuses to pair with
# promote. SP_NO_ALLOC_REPORT: the generated TU's report tags compile to nothing, so a
# TU compiled with it references no reporter symbol, and sp_alloc.c compiled
# with it defines none (no counters, no type-name table, no constructor).
no-bigint-test: $(SPINEL) $(SP_RT_LIB) $(SP_BIGINT_NONE_OBJ) $(SPINEL_TIMEOUT)
	@tmp=$$(mktemp -d /tmp/spinel-nobig.XXXXXX); ok=1; d=test/small-target; \
	$(SPINEL) --no-bigint --profile $$d/no_bigint_loop.rb -o "$$tmp/t" >"$$tmp/cc.out" 2>&1 || { echo "no-bigint-test: FAIL (compile)"; tail -5 "$$tmp/cc.out"; ok=0; }; \
	if [ $$ok -eq 1 ]; then \
	  $(TIMEOUT60) "$$tmp/t" > "$$tmp/out" 2>&1; cmp -s "$$tmp/out" $$d/no_bigint_loop.rb.expected || { echo "no-bigint-test: FAIL (output)"; diff $$d/no_bigint_loop.rb.expected "$$tmp/out" | head -5; ok=0; }; \
	  if command -v nm >/dev/null 2>&1; then \
	    nm "$$tmp/t" | grep -q ' sp_bigint_' && { echo "no-bigint-test: FAIL (bigint runtime still linked)"; nm "$$tmp/t" | grep ' sp_bigint_' | head -3; ok=0; }; \
	  fi; \
	fi; \
	$(SPINEL) --no-bigint --profile $$d/no_bigint_boxed.rb -o "$$tmp/b" >"$$tmp/b.out" 2>&1 || { echo "no-bigint-test: FAIL (boxed: compile)"; tail -5 "$$tmp/b.out"; ok=0; }; \
	if [ -x "$$tmp/b" ]; then \
	  $(TIMEOUT60) "$$tmp/b" > "$$tmp/bout" 2>&1; cmp -s "$$tmp/bout" $$d/no_bigint_boxed.rb.expected || { echo "no-bigint-test: FAIL (boxed: output)"; diff $$d/no_bigint_boxed.rb.expected "$$tmp/bout" | head -5; ok=0; }; \
	  if command -v nm >/dev/null 2>&1; then \
	    nm -S "$$tmp/b" 2>/dev/null | awk '$$4 ~ /^sp_bigint_/ { print $$2, $$4 }' | \
	      while read sz fn; do [ $$((0x$$sz)) -gt 64 ] && echo "$$fn"; done > "$$tmp/bnm"; \
	    [ -s "$$tmp/bnm" ] && { echo "no-bigint-test: FAIL (boxed: the bigint runtime is linked, not lib/sp_bigint_none.o)"; head -3 "$$tmp/bnm"; ok=0; }; \
	  fi; \
	fi; \
	$(SPINEL) --no-bigint $$d/no_bigint_literal.rb -o "$$tmp/l" >"$$tmp/l.out" 2>&1 && { echo "no-bigint-test: FAIL (Bignum literal compiled)"; ok=0; }; \
	grep -q 'no_bigint_literal.rb:4: --no-bigint' "$$tmp/l.out" || { echo "no-bigint-test: FAIL (literal refusal not at its line)"; head -3 "$$tmp/l.out"; ok=0; }; \
	$(SPINEL) --no-bigint $$d/no_bigint_argument.rb -o "$$tmp/a" >"$$tmp/a.out" 2>&1 && { echo "no-bigint-test: FAIL (a Bignum argument compiled)"; ok=0; }; \
	grep -q 'no_bigint_argument.rb:4: --no-bigint' "$$tmp/a.out" || { echo "no-bigint-test: FAIL (argument refusal not at its line)"; head -3 "$$tmp/a.out"; ok=0; }; \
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
	  [ $$ok -eq 1 ] && nm "$$tmp/a.o" | grep -qE 'sp_alloc_report|sp_alloc_stats' && { echo "no-alloc-report-test: FAIL (sp_alloc.c still defines the reporter)"; nm "$$tmp/a.o" | grep -E 'sp_alloc_report|sp_alloc_stats' | head -3; ok=0; }; \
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

# Skip cat only for empty logs. A missing or unreadable log must fail the test.
FINISH_TEST_RESULT = if [ ! -f "$$tmp/log" ] || [ -s "$$tmp/log" ]; then cat "$$tmp/log" || ok=0; fi; \
                     rm -rf "$$tmp"; echo $$ok > "$@"

# Count first records to catch empty files, ignoring trailing newlines as before.
CHECK_TEST_RESULTS = awk 'FNR == 1 && /^1$$/ { passed++; next } \
                           length { bad = 1 } \
                           END { if (bad || passed != ARGC - 1) exit 1 }'

# These gate drivers and sub-makes never schedule gc-minor-test themselves.
# Leave discovery to test-run. Any unlisted goal keeps the full graph.
ifeq ($(filter-out gate-legs test test-corpus clean-test-results test-pch \
                   test-corpus-summary test-corpus-results pkg-ondemand-test \
                   bench optcarrot rubyboy compile-time-test rubyspec-gate,$(MAKECMDGOALS)),)
gc-minor-test:
	+@$(MAKE) --no-print-directory gc-minor-test
else
GC_MINOR_TESTS := $(call rb_grep,-l '^\# spinel: gc-minor$$',test test/share)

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
	@$(CHECK_TEST_RESULTS) $(GC_MINOR_RESULTS) </dev/null && echo "$@: pass"
endif
# One program per job, in its own temp dir; its FAIL lines print in one piece
# when it is done and its result file records 1 (pass) or 0.
# The sharing fixtures must exercise their handle and snapshot roots here too.
build/gc-minor-results/%.res: test/%.rb FORCE | $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB) $(SPINEL_TIMEOUT)
	@[ -d "$(@D)" ] || mkdir -p "$(@D)" || exit 1; \
	tmp=$$(mktemp -d /tmp/spinel-gcminor.XXXXXX) || exit 1; ok=1; src=$<; \
	{ \
	  bn=$${src##*/}; bn=$${bn%.rb}; \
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
	$(FINISH_TEST_RESULT)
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
	if [ "$$(grep -Ec 'SP_GC_STORE_STATIC\(self->iv_(left|right|tag),' "$$tmp/ny.init")" != 3 ] || grep -qE 'sp_gc_wb|SP_WBO' "$$tmp/ny.init"; then \
	  echo "gc-minor-test: FAIL (expected three barrier-free stores of nil or a static String)"; ok=0; fi; \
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
	l3=; l17=; case "$$(uname -s)" in Linux|Darwin|FreeBSD|OpenBSD) l3=3:; l17=17:;; esac; \
	for f in "required_lib.rb:$${l3}in .Lib#inner'" "required_lib.rb:\([0-9]*:\)\{0,1\}in .Lib#boom'" "required_lib.rb:\([0-9]*:\)\{0,1\}in .Lib.go'" "required_main.rb:\([0-9]*:\)\{0,1\}in .Top#run'" "required_lib.rb:$${l17}in .lib_inner'" "required_lib.rb:\([0-9]*:\)\{0,1\}in .lib_outer'" "required_main.rb:\([0-9]*:\)\{0,1\}in .entry_run'"; do \
	  grep -q "$$f" "$$tmp/rq.out" || { echo "backtrace-test: FAIL (#7658: no frame $$f)"; cat "$$tmp/rq.out"; ok=0; }; \
	done; \
	grep -qE "required_main.rb:([0-9]*:)?in .(Lib|lib_)" "$$tmp/rq.out" && { echo "backtrace-test: FAIL (#7658: a Lib frame names the entry script)"; cat "$$tmp/rq.out"; ok=0; }; \
	case "$$(uname -s)" in Linux|Darwin|FreeBSD|OpenBSD) \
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
	    { echo "backtrace-test: FAIL (a joint guard's first index raised under another statement's line)"; cat "$$tmp/jg.out"; ok=0; }; \
	  $(SPINEL) --debug --no-inline-hot test/backtrace/repeated_raise.rb -o "$$tmp/rr" >/dev/null 2>&1 || \
	    { echo "backtrace-test: FAIL (compile repeated_raise)"; ok=0; }; \
	  "$$tmp/rr" > "$$tmp/rr.out" 2>&1; \
	  for f in "repeated_raise.rb:10:in .find'" "repeated_raise.rb:11:in .block in find'" "repeated_raise.rb:13:in .lookup'" "^same$$" "^fast$$"; do \
	    grep -q "$$f" "$$tmp/rr.out" || { echo "backtrace-test: FAIL (repeated raises: no $$f; each one's lines asked of addr2line again?)"; cat "$$tmp/rr.out"; ok=0; }; \
	  done;; \
	esac; \
	$(SPINEL) -g test/backtrace/cold_split.rb -o "$$tmp/cs" >/dev/null 2>&1 || \
	  { echo "backtrace-test: FAIL (compile cold_split)"; ok=0; }; \
	"$$tmp/cs" > "$$tmp/cs.out" 2>&1; \
	grep -q "in .Spike[.]inner'" "$$tmp/cs.out" || \
	  { echo "backtrace-test: FAIL (-g: no Spike.inner frame)"; cat "$$tmp/cs.out"; ok=0; }; \
	case "$$(uname -s)" in Linux|Darwin) \
	  [ "$$(grep -c "in .Spike[.]inner'" "$$tmp/cs.out")" -lt 2 ] || grep -q "cold_split.rb:15:in .Spike[.]inner'" "$$tmp/cs.out" || \
	    { echo "backtrace-test: FAIL (-g: Spike.inner is in two frames and none is at the raising line 15)"; cat "$$tmp/cs.out"; ok=0; };; \
	esac; \
	[ -z "$$(uniq -d "$$tmp/cs.out")" ] || \
	  { echo "backtrace-test: FAIL (-g: one frame named twice in a row, again for its cold piece)"; cat "$$tmp/cs.out"; ok=0; }; \
	grep -qE "in .[^']*[.](cold|part|isra|constprop)" "$$tmp/cs.out" && \
	  { echo "backtrace-test: FAIL (-g: a frame keeps the C compiler's clone suffix)"; cat "$$tmp/cs.out"; ok=0; }; \
	case "$$(uname -s)" in FreeBSD|OpenBSD) \
	  $(SPINEL) --debug --no-inline-hot --cc="$${CC:-cc} -no-pie -fno-pie" test/backtrace/block_frames.rb -o "$$tmp/np" >/dev/null 2>&1 || \
	    { echo "backtrace-test: FAIL (compile block_frames, non-PIE)"; ok=0; }; \
	  "$$tmp/np" > "$$tmp/np.out" 2>&1; \
	  for f in "block_frames.rb:14:in .block in Runner#run'" "block_frames.rb:29:in .block in <main>'" "block_frames_lib.rb:2:in .block in lib_blocks'"; do \
	    grep -q "$$f" "$$tmp/np.out" || { echo "backtrace-test: FAIL (a non-PIE executable: no $$f)"; cat "$$tmp/np.out"; ok=0; }; \
	  done;; \
	esac; \
	case "$$(uname -s)" in Linux|Darwin|FreeBSD|OpenBSD) \
	  $(SPINEL) --debug --no-inline-hot test/backtrace/chdir_before_raise.rb -o "$$tmp/cb" >/dev/null 2>&1 || \
	    { echo "backtrace-test: FAIL (compile chdir_before_raise)"; ok=0; }; \
	  (cd "$$tmp" && ./cb) > "$$tmp/cb.out" 2>&1; \
	  for f in "chdir_before_raise.rb:8:in .block in Runner#run'" "chdir_before_raise.rb:15:in .<main>'"; do \
	    grep -q "$$f" "$$tmp/cb.out" || { echo "backtrace-test: FAIL (a program that changed its directory: no $$f)"; cat "$$tmp/cb.out"; ok=0; }; \
	  done; \
	  mkdir -p "$$tmp/cwd" "$$tmp/one/cb" "$$tmp/two" "$$tmp/other"; \
	  cp "$$tmp/cb" "$$tmp/cwd/cb"; cp "$$tmp/cb" "$$tmp/two/cb"; \
	  $(SPINEL) --debug --no-inline-hot test/backtrace/block_frames.rb -o "$$tmp/other/cb" >/dev/null 2>&1 || \
	    { echo "backtrace-test: FAIL (compile block_frames as other/cb)"; ok=0; }; \
	  for pv in ":$$tmp/other:$$PATH" "$$PATH:" "/nonexistent::$$tmp/other:$$PATH" "$$tmp/nonexistent:$$PATH:"; do \
	    (cd "$$tmp/cwd" && PATH="$$pv" cb) > "$$tmp/pc.out" 2>&1; \
	    grep -q "chdir_before_raise.rb:15:in .<main>'" "$$tmp/pc.out" || \
	      { echo "backtrace-test: FAIL (found by name through an empty PATH component in \"$$pv\": no line)"; cat "$$tmp/pc.out"; ok=0; }; \
	  done; \
	  (cd "$$tmp" && PATH="$$tmp/one:$$tmp/two:$$PATH" cb) > "$$tmp/pd.out" 2>&1; \
	  grep -q "chdir_before_raise.rb:15:in .<main>'" "$$tmp/pd.out" || \
	    { echo "backtrace-test: FAIL (found by name past a directory of the same name: no line)"; cat "$$tmp/pd.out"; ok=0; };; \
	esac; \
	case "$$(uname -s)" in Linux|Darwin) \
	  $(SPINEL) -g test/backtrace/unread_rescue.rb -o "$$tmp/ur" >/dev/null 2>&1 || \
	    { echo "backtrace-test: FAIL (compile unread_rescue)"; ok=0; }; \
	  mkdir -p "$$tmp/ask"; \
	  for t in atos addr2line; do printf '#!/bin/sh\ntouch "%s/asked"\n' "$$tmp" > "$$tmp/ask/$$t"; chmod +x "$$tmp/ask/$$t"; done; \
	  PATH="$$tmp/ask:$$PATH" "$$tmp/ur" > "$$tmp/ur.out" 2>&1; \
	  [ "$$(cat "$$tmp/ur.out")" = "rescued" ] && [ ! -e "$$tmp/asked" ] || \
	    { echo "backtrace-test: FAIL (a rescue that reads no backtrace named its frames)"; cat "$$tmp/ur.out"; ok=0; }; \
	  PATH="$$tmp/ask:$$PATH" "$$tmp/ur" read > "$$tmp/ur.out" 2>&1; \
	  [ -e "$$tmp/asked" ] || \
	    { echo "backtrace-test: FAIL (a read backtrace named no frame)"; cat "$$tmp/ur.out"; ok=0; };; \
	esac; \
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
# class under its qualified name (`Outer::Box`), but the compiler's class table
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
	@$(CHECK_TEST_RESULTS) $(RBS_SEED_RESULTS) </dev/null && echo "$@: pass"
# The extractor must sit beside $(SPINEL) before any check compiles.
rbs-seed-extractor: $(SPINEL) $(RBS_EXTRACT_BIN)
	@cp -f $(RBS_EXTRACT_BIN) $(dir $(SPINEL))spinel_rbs_extract
# One check per job: each runs in its own temp dir, prints its FAIL lines
# in one piece when done, and records 1 (pass) or 0 in its result file.
build/rbs-seed-results/%.res: FORCE | rbs-seed-extractor $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@[ -d "$(@D)" ] || mkdir -p "$(@D)" || exit 1; \
	tmp=$$(mktemp -d /tmp/spinel-rbsseed.XXXXXX) || exit 1; ok=1; \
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
	dyn_send_attr_writer_seed_contradiction) \
	$(SPINEL) test/rbs-seed/dyn_send_attr_writer_seed_contradiction.rb --rbs test/rbs-seed/sig -o "$$tmp/dawc" >/dev/null 2>&1 && \
	  "$$tmp/dawc" > "$$tmp/dawc.out" 2>/dev/null && cmp -s "$$tmp/dawc.out" test/rbs-seed/dyn_send_attr_writer_seed_contradiction.expected || { echo "rbs-seed-test: FAIL (a runtime-name send arm of an attr writer contradicting the seeded ivar: did not build, or did not raise TypeError when chosen)"; ok=0; }; \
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
	nested_array_seed_conflict_computed_set) \
	if $(SPINEL) test/rbs-seed/nested_array_seed_conflict_computed_set.rb --rbs test/rbs-seed/sig -o "$$tmp/nscc" >"$$tmp/nscc.err" 2>&1; then \
	  echo "rbs-seed-test: FAIL (a nested seed against rows of the other kind in a class a computed instance_variable_set reaches was not refused)"; ok=0; \
	elif ! grep -q 'seed contradicted' "$$tmp/nscc.err"; then \
	  echo "rbs-seed-test: FAIL (nested seed conflict with a computed instance_variable_set refused for another reason)"; sed -n 1,2p "$$tmp/nscc.err"; ok=0; fi; \
	;; \
	nested_array_seed_conflict_insert) \
	if $(SPINEL) test/rbs-seed/nested_array_seed_conflict_insert.rb --rbs test/rbs-seed/sig -o "$$tmp/nsci" >"$$tmp/nsci.err" 2>&1; then \
	  echo "rbs-seed-test: FAIL (an Integer row inserted into an Array[Array[Float]] seed was not refused)"; ok=0; \
	elif ! grep -q 'seed contradicted' "$$tmp/nsci.err"; then \
	  echo "rbs-seed-test: FAIL (the row inserted against a nested seed was refused for another reason)"; sed -n 1,2p "$$tmp/nsci.err"; ok=0; fi; \
	;; \
	boxed_row_then_conflict) \
	if $(SPINEL) test/rbs-seed/boxed_row_then_conflict.rb --rbs test/rbs-seed/sig -o "$$tmp/brc" >"$$tmp/brc.err" 2>&1; then \
	  echo "rbs-seed-test: FAIL (an Integer row and a Float row after a boxed row met an Array[Array[Integer]] seed and were not refused)"; ok=0; \
	elif ! grep -q 'seed contradicted' "$$tmp/brc.err"; then \
	  echo "rbs-seed-test: FAIL (the rows after a boxed row refused for another reason)"; sed -n 1,2p "$$tmp/brc.err"; ok=0; fi; \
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
	$(SPINEL) test/rbs-seed/implicit_conv_no_method.rb \
	  -c --no-line-map -o "$$tmp/icnm.c" >"$$tmp/icnm.err" 2>&1; \
	if $(CC) -O0 -Ilib "$$tmp/icnm.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/icnm" 2>>"$$tmp/icnm.err"; then \
	  "$$tmp/icnm" > "$$tmp/icnm.out" 2>&1; \
	  grep -qx '"no implicit conversion of Inert into String"' "$$tmp/icnm.out" || { echo "rbs-seed-test: FAIL (an object with no #to_str in a String slot did not raise CRuby's TypeError)"; sed -n 1,5p "$$tmp/icnm.out"; ok=0; }; \
	else echo "rbs-seed-test: FAIL (implicit_conv_no_method: C did not compile)"; sed -n 1,5p "$$tmp/icnm.err"; ok=0; fi; \
	;; \
	typed_slot_block_key) \
	if $(SPINEL) test/rbs-seed/typed_slot_block_key.rb \
	     -c --no-line-map -o "$$tmp/tsbk.c" >"$$tmp/tsbk.out" 2>&1; then \
	  echo "rbs-seed-test: FAIL (a foreign key reached a typed block parameter)"; ok=0; \
	else grep -q "a key of another class than the hash's keys" "$$tmp/tsbk.out" || { echo "rbs-seed-test: FAIL (foreign block key rejected without saying why)"; sed -n 1,5p "$$tmp/tsbk.out"; ok=0; }; fi; \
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
	if grep -qE "warning:.*RBS|warning: --rbs" "$$tmp/sro.err"; then echo "rbs-seed-test: FAIL (strict_rbs_ok dropped an annotation)"; cat "$$tmp/sro.err"; ok=0; fi; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/sro.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/sro" 2>"$$tmp/sro.cc"; then \
	  "$$tmp/sro" > "$$tmp/sro.out" 2>/dev/null && \
	  cmp -s "$$tmp/sro.out" test/rbs-seed/strict_rbs_ok.expected || { echo "rbs-seed-test: FAIL (strict_rbs_ok output mismatch)"; diff -u test/rbs-seed/strict_rbs_ok.expected "$$tmp/sro.out" || true; ok=0; }; \
	else echo "rbs-seed-test: FAIL (strict_rbs_ok: failed under --strict-rbs)"; sed -n 1,10p "$$tmp/sro.err" "$$tmp/sro.cc"; ok=0; fi; \
	;; \
	strict_rbs_dynamic_new) \
	if $(SPINEL) test/rbs-seed/strict_rbs_dynamic_new.rb --rbs test/rbs-seed/sig --strict-rbs \
	     -o "$$tmp/sdn" >"$$tmp/sdn.err" 2>&1; then \
	  "$$tmp/sdn" > "$$tmp/sdn.out" 2>/dev/null && \
	  cmp -s "$$tmp/sdn.out" test/rbs-seed/strict_rbs_dynamic_new.expected || { echo "rbs-seed-test: FAIL (strict_rbs_dynamic_new output mismatch)"; ok=0; }; \
	else echo "rbs-seed-test: FAIL (strict_rbs_dynamic_new: --strict-rbs refused a speculative dynamic new)"; sed -n 1,5p "$$tmp/sdn.err"; ok=0; fi; \
	for arg in '*[7]' '*[7], up: nil'; do \
	  sed "s/StrictDynNewJob.new(7)/StrictDynNewJob.new($$arg)/" test/rbs-seed/strict_rbs_dynamic_new.rb > "$$tmp/good.rb"; \
	  if ! $(SPINEL) "$$tmp/good.rb" --rbs test/rbs-seed/sig --strict-rbs -c -o "$$tmp/good.c" > "$$tmp/good.err" 2>&1; then \
	    echo "rbs-seed-test: FAIL (strict_rbs_dynamic_new: $$arg rejected)"; cat "$$tmp/good.err"; ok=0; fi; \
	done; \
	for arg in '"bad"' '*["bad"]' '*["bad"], up: nil'; do \
	  sed "s/StrictDynNewJob.new(7)/StrictDynNewJob.new($$arg)/" test/rbs-seed/strict_rbs_dynamic_new.rb > "$$tmp/direct.rb"; \
	  if $(SPINEL) "$$tmp/direct.rb" --rbs test/rbs-seed/sig --strict-rbs -c -o "$$tmp/direct.c" > "$$tmp/direct.err" 2>&1 || \
	     ! grep -q 'parameter id of initialize is declared Integer but this call passes String' "$$tmp/direct.err"; then \
	    echo "rbs-seed-test: FAIL (strict_rbs_dynamic_new: $$arg went undiagnosed)"; ok=0; fi; \
	done; \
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
	$(FINISH_TEST_RESULT)
build/rbs-seed-results/%.run: FORCE | rbs-seed-extractor $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@[ -d "$(@D)" ] || mkdir -p "$(@D)" || exit 1; \
	tmp=$$(mktemp -d /tmp/spinel-rbsseed.XXXXXX) || exit 1; ok=1; t=$*; \
	{ \
	  $(SPINEL) test/rbs-seed/$$t.rb --rbs test/rbs-seed/sig -c --no-line-map -o "$$tmp/$$t.c" 2>/dev/null; \
	  if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/$$t.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/$$t" 2>"$$tmp/$$t.err"; then \
	    "$$tmp/$$t" > "$$tmp/$$t.out" 2>/dev/null || { echo "rbs-seed-test: FAIL ($$t exited nonzero)"; ok=0; }; \
	    cmp -s "$$tmp/$$t.out" test/rbs-seed/$$t.expected || { echo "rbs-seed-test: FAIL ($$t output mismatch)"; diff -u test/rbs-seed/$$t.expected "$$tmp/$$t.out" || true; ok=0; }; \
	  else echo "rbs-seed-test: FAIL ($$t: C did not compile)"; sed -n 1,10p "$$tmp/$$t.err"; ok=0; fi; \
	} > "$$tmp/log" 2>&1; \
	$(FINISH_TEST_RESULT)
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
	for tp in methods=methods.rb:8 warnings=warnings.rb:7 syntax_error=syntax_error.rb:4 false_positives=none; do \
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
                     redefine_unannotated redefine_unannotated_req redefine_define_method redefine_class_eval redefine_ignored redefine_refused mixin_contradicted analyzer_warnings dump_ast_malformed \
                     contradiction_inline contradiction_io_new contradiction_param_reassign objarray_boxed desugared_warnings self_types_agree sclass_receiver_def uncalled_method
INLINE_RBS_PARITY += flag_types self_types optional_on_rest
INLINE_RBS_PARITY += type_variables
INLINE_RBS_PARITY += singleton_class_defs
INLINE_RBS_PARITY += block_types proc_types
INLINE_RBS_PARITY += top_level_defs
INLINE_RBS_PARITY += mixin_applied
INLINE_RBS_RESULTS := $(patsubst %,build/inline-rbs-results/%.par,$(INLINE_RBS_PARITY)) \
                      $(patsubst %,build/inline-rbs-results/%.res,$(INLINE_RBS_CHECKS))
inline-rbs-test: $(INLINE_RBS_RESULTS)
	@$(CHECK_TEST_RESULTS) $(INLINE_RBS_RESULTS) </dev/null && echo "$@: pass"
IRB := test/inline-rbs
# A warning says an annotation was not applied; tools/inline_rbs_ignored.sh
# proves it, by removing every annotation a compile warned about and getting
# the same C. Run in the check's own mode and in the corpus's.
IRB_IGNORED = for fl in "" --int-overflow=promote; do tools/inline_rbs_ignored.sh $(SPINEL) $(IRB)/$(1) $$fl || ok=0; done
build/inline-rbs-results/%.par: FORCE | rbs-seed-extractor $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@[ -d "$(@D)" ] || mkdir -p "$(@D)" || exit 1; \
	tmp=$$(mktemp -d /tmp/spinel-inlinerbs.XXXXXX) || exit 1; ok=1; t=$*; \
	{ \
	  $(SPINEL) $(IRB)/$$t.rb -c --no-line-map -o "$$tmp/inline.c" 2>"$$tmp/inline.err" || { echo "inline-rbs-test: FAIL ($$t: the inline compile failed)"; sed -n 1,5p "$$tmp/inline.err"; ok=0; }; \
	  if [ "$$t" = association ]; then \
	    grep -q 'association.rb:10:3: warning: inline RBS' "$$tmp/inline.err" && [ "$$(grep -c 'warning: inline RBS' "$$tmp/inline.err")" = 1 ] || { echo "inline-rbs-test: FAIL (association: expected one unused leading attribute annotation)"; cat "$$tmp/inline.err"; ok=0; }; \
	    if grep -Evq '^Wrote |association.rb:10:3: warning: inline RBS' "$$tmp/inline.err"; then echo "inline-rbs-test: FAIL (association: unexpected diagnostics)"; cat "$$tmp/inline.err"; ok=0; fi; \
	    $(call IRB_IGNORED,association.rb); \
	  elif [ -s "$$tmp/inline.err" ] && grep -vq '^Wrote ' "$$tmp/inline.err"; then echo "inline-rbs-test: FAIL ($$t: the inline compile printed a diagnostic)"; sed -n 1,5p "$$tmp/inline.err"; ok=0; fi; \
	  $(SPINEL) $(IRB)/$$t.rb --no-inline-rbs --rbs $(IRB)/sig/$$t -c --no-line-map -o "$$tmp/rbs.c" >/dev/null 2>"$$tmp/rbs.err" || { echo "inline-rbs-test: FAIL ($$t: the --rbs compile failed)"; ok=0; }; \
	  if grep -q 'warning: --rbs' "$$tmp/rbs.err"; then echo "inline-rbs-test: FAIL ($$t: the --rbs compile printed a warning)"; sed -n 1,5p "$$tmp/rbs.err"; ok=0; fi; \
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
	$(FINISH_TEST_RESULT)
build/inline-rbs-results/%.res: FORCE | rbs-seed-extractor $(SP_RT_LIB) $(SPINEL_TIMEOUT)
	@[ -d "$(@D)" ] || mkdir -p "$(@D)" || exit 1; \
	tmp=$$(mktemp -d /tmp/spinel-inlinerbs.XXXXXX) || exit 1; ok=1; \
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
	if ! $(SPINEL) $(IRB)/syntax_error.rb -c --no-line-map -o "$$tmp/s.c" >"$$tmp/s.err" 2>&1; then echo "inline-rbs-test: FAIL (syntax_error.rb did not compile)"; sed -n 1,5p "$$tmp/s.err"; ok=0; \
	else for at in 4:3 7:3 10:21; do \
	  grep -q "syntax_error.rb:$$at: warning: inline RBS: this comment is not applied: it does not parse" "$$tmp/s.err" || { echo "inline-rbs-test: FAIL (syntax_error.rb: no warning at $$at)"; sed -n 1,9p "$$tmp/s.err"; ok=0; }; done; \
	  [ "$$(grep -c 'warning: inline RBS' "$$tmp/s.err")" = 3 ] || { echo "inline-rbs-test: FAIL (syntax_error.rb: expected 3 warnings)"; cat "$$tmp/s.err"; ok=0; }; fi; \
	$(call IRB_IGNORED,syntax_error.rb); \
	;; \
	syntax_error_rbs) \
	if $(SPINEL) $(IRB)/syntax_error_rbs.rb -c --no-line-map -o "$$tmp/s.c" >"$$tmp/s.err" 2>&1; then echo "inline-rbs-test: FAIL (a malformed # @rbs line compiled)"; ok=0; \
	else grep -q 'syntax_error_rbs.rb:3:13: inline RBS syntax error' "$$tmp/s.err" || { echo "inline-rbs-test: FAIL (a malformed # @rbs line was not reported at its line and column)"; sed -n 1,5p "$$tmp/s.err"; ok=0; }; \
	grep -q 'does not start with `@rbs`' "$$tmp/s.err" && ! grep -q '`# :`' "$$tmp/s.err" || { echo "inline-rbs-test: FAIL (the hint for a malformed # @rbs line is not about # @rbs)"; sed -n 1,5p "$$tmp/s.err"; ok=0; }; fi; \
	;; \
	syntax_error_multiline) \
	if ! $(SPINEL) $(IRB)/syntax_error_multiline.rb -c --no-line-map -o "$$tmp/s.c" >"$$tmp/s.err" 2>&1; then echo "inline-rbs-test: FAIL (syntax_error_multiline.rb did not compile)"; sed -n 1,5p "$$tmp/s.err"; ok=0; \
	else for at in 4:3; do \
	  grep -q "syntax_error_multiline.rb:$$at: warning: inline RBS: this comment is not applied: it does not parse" "$$tmp/s.err" || { echo "inline-rbs-test: FAIL (syntax_error_multiline.rb: no warning at $$at)"; sed -n 1,9p "$$tmp/s.err"; ok=0; }; done; \
	  [ "$$(grep -c 'warning: inline RBS' "$$tmp/s.err")" = 1 ] || { echo "inline-rbs-test: FAIL (syntax_error_multiline.rb: expected 1 warnings)"; cat "$$tmp/s.err"; ok=0; }; fi; \
	$(call IRB_IGNORED,syntax_error_multiline.rb); \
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
	  for ln in 6 12 16 19 22 30 35 38 45 50 55 60 65 71 77; do \
	    grep -q "placements.rb:$$ln:[0-9:]* warning: inline RBS" "$$tmp/i.err" || { echo "inline-rbs-test: FAIL (placements: no unused-annotation warning at line $$ln)"; ok=0; }; \
	  done; \
	  [ "$$(grep -c 'warning: inline RBS' "$$tmp/i.err")" = 15 ] || { echo "inline-rbs-test: FAIL (placements: expected fifteen unused-annotation warnings)"; cat "$$tmp/i.err"; ok=0; }; \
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
	mixin_contradicted) \
	$(SPINEL) $(IRB)/mixin_truthful.rb -c --no-line-map -o "$$tmp/t.c" 2>"$$tmp/t.err" || { echo "inline-rbs-test: FAIL (mixin_truthful: a true annotation on a mixed-in module's method stopped the compile)"; sed -n 1,5p "$$tmp/t.err"; ok=0; }; \
	if grep -vq '^Wrote ' "$$tmp/t.err"; then echo "inline-rbs-test: FAIL (mixin_truthful: the compile printed a diagnostic)"; sed -n 1,5p "$$tmp/t.err"; ok=0; fi; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/t.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/x" 2>/dev/null; then \
	  "$$tmp/x" > "$$tmp/x.out" 2>"$$tmp/x.err"; rc=$$?; [ $$rc -eq 0 ] || { echo "inline-rbs-test: FAIL (mixin_truthful exited $$rc; CRuby exits 0)"; ok=0; }; \
	  cmp -s "$$tmp/x.out" $(IRB)/mixin_truthful.expected || { echo "inline-rbs-test: FAIL (mixin_truthful output differs from CRuby)"; ok=0; }; \
	else echo "inline-rbs-test: FAIL (mixin_truthful: C did not compile)"; ok=0; fi; \
	for g in mixin_class_first mixin_module_first; do \
	  $(SPINEL) $(IRB)/mixin_per_class.rb --rbs $(IRB)/sig/$$g -c --no-line-map -o "$$tmp/o.c" 2>"$$tmp/o.err" || { echo "inline-rbs-test: FAIL ($$g: a class's --rbs signature beside the module's stopped the compile)"; sed -n 1,5p "$$tmp/o.err"; ok=0; }; \
	  grep -q 'float sp_Left_id(sp_Left \*self, sp_o*float lv_x)' "$$tmp/o.c" && grep -q 'sp_String \* sp_Right_id(sp_Right \*self, sp_String \* lv_x)' "$$tmp/o.c" || { echo "inline-rbs-test: FAIL ($$g: the class's own signature did not stay on its copy beside the module's)"; ok=0; }; \
	done; \
	for g in mixin_reader_module_first mixin_reader_class_first; do \
	  if $(SPINEL) $(IRB)/mixin_reader_ivar.rb --rbs $(IRB)/sig/$$g -c --no-line-map -o "$$tmp/v.c" >"$$tmp/v.err" 2>&1; then echo "inline-rbs-test: FAIL ($$g: a module reader's --rbs return that disagrees with the class's ivar declaration compiled)"; ok=0; fi; \
	  grep -q "contradicted: the return declaration of C#items disagrees with the declared type of C @items" "$$tmp/v.err" || { echo "inline-rbs-test: FAIL ($$g: the reader's return was not checked against the class's ivar declaration)"; sed -n 1,5p "$$tmp/v.err"; ok=0; }; \
	done; \
	for g in "mixin_reader_extend.rb --rbs $(IRB)/sig/mixin_reader_extend" "mixin_reader_extend_inline.rb --rbs $(IRB)/sig/mixin_reader_extend_inline" "mixin_reader_extend_inline_late.rb --rbs $(IRB)/sig/mixin_reader_extend_inline" mixin_reader_extend_inline_reader.rb reader_sides_class_first.rb reader_sides_instance_first.rb "strict_setter_instance_side.rb --strict-rbs"; do \
	  b=$${g%%.rb*}; \
	  $(SPINEL) $(IRB)/$$g -c --no-line-map -o "$$tmp/w.c" >"$$tmp/w.err" 2>&1 || { echo "inline-rbs-test: FAIL ($$b: a class object's and an instance's variable of one name with two types were refused)"; sed -n 1,5p "$$tmp/w.err"; ok=0; continue; }; \
	  if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/w.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/wz" 2>/dev/null; then \
	    "$$tmp/wz" > "$$tmp/wz.out" 2>"$$tmp/wz.err"; rc=$$?; [ $$rc -eq 0 ] || { echo "inline-rbs-test: FAIL ($$b exited $$rc; CRuby exits 0)"; ok=0; }; \
	    cmp -s "$$tmp/wz.out" $(IRB)/$$b.expected || { echo "inline-rbs-test: FAIL ($$b output differs from CRuby)"; ok=0; }; \
	  else echo "inline-rbs-test: FAIL ($$b: C did not compile)"; ok=0; fi; \
	done; \
	$(SPINEL) $(IRB)/mixin_reader_extend_and_include.rb -c --no-line-map -o "$$tmp/w.c" >"$$tmp/w.err" 2>&1 || { echo "inline-rbs-test: FAIL (mixin_reader_extend_and_include: readers mixed in on the two sides with two return types were refused)"; sed -n 1,5p "$$tmp/w.err"; ok=0; }; \
	[ "$$(grep -c "warning: inline RBS: the signature of .items. is not applied to its copy in C" "$$tmp/w.err")" = 2 ] || { echo "inline-rbs-test: FAIL (mixin_reader_extend_and_include: expected a warning for each of the two signatures)"; sed -n 1,5p "$$tmp/w.err"; ok=0; }; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/w.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/wy" 2>/dev/null; then \
	  "$$tmp/wy" > "$$tmp/wy.out" 2>"$$tmp/wy.err"; rc=$$?; [ $$rc -eq 0 ] || { echo "inline-rbs-test: FAIL (mixin_reader_extend_and_include exited $$rc; CRuby exits 0)"; ok=0; }; \
	  cmp -s "$$tmp/wy.out" $(IRB)/mixin_reader_extend_and_include.expected || { echo "inline-rbs-test: FAIL (mixin_reader_extend_and_include output differs from CRuby)"; ok=0; }; \
	else echo "inline-rbs-test: FAIL (mixin_reader_extend_and_include: C did not compile)"; ok=0; fi; \
	$(SPINEL) $(IRB)/mixin_reader_sides_mixed.rb --rbs $(IRB)/sig/mixin_reader_sides_mixed -c --no-line-map -o "$$tmp/w.c" >"$$tmp/w.err" 2>&1 || { echo "inline-rbs-test: FAIL (mixin_reader_sides_mixed: an inline reader signature beside a --rbs one on the other side was refused)"; sed -n 1,5p "$$tmp/w.err"; ok=0; }; \
	[ "$$(grep -c "warning: .*the signature of .items. is not applied to its copy in C" "$$tmp/w.err")" = 2 ] || { echo "inline-rbs-test: FAIL (mixin_reader_sides_mixed: expected a warning for each of the two signatures)"; sed -n 1,5p "$$tmp/w.err"; ok=0; }; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/w.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/wm" 2>/dev/null; then \
	  "$$tmp/wm" > "$$tmp/wm.out" 2>"$$tmp/wm.err"; rc=$$?; [ $$rc -eq 0 ] || { echo "inline-rbs-test: FAIL (mixin_reader_sides_mixed exited $$rc; CRuby exits 0)"; ok=0; }; \
	  cmp -s "$$tmp/wm.out" $(IRB)/mixin_reader_sides_mixed.expected || { echo "inline-rbs-test: FAIL (mixin_reader_sides_mixed output differs from CRuby)"; ok=0; }; \
	else echo "inline-rbs-test: FAIL (mixin_reader_sides_mixed: C did not compile)"; ok=0; fi; \
	$(SPINEL) $(IRB)/mixin_reader_sides_unapplied.rb -c --no-line-map -o "$$tmp/w.c" >"$$tmp/w.err" 2>&1 || { echo "inline-rbs-test: FAIL (mixin_reader_sides_unapplied did not compile)"; sed -n 1,5p "$$tmp/w.err"; ok=0; }; \
	if grep -q "is not applied to its copy in C" "$$tmp/w.err"; then echo "inline-rbs-test: FAIL (mixin_reader_sides_unapplied: an inline signature that is not applied was held against the other side)"; sed -n 1,5p "$$tmp/w.err"; ok=0; fi; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/w.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/wu" 2>/dev/null; then \
	  "$$tmp/wu" > "$$tmp/wu.out" 2>"$$tmp/wu.err"; rc=$$?; [ $$rc -eq 0 ] || { echo "inline-rbs-test: FAIL (mixin_reader_sides_unapplied exited $$rc; CRuby exits 0)"; ok=0; }; \
	  cmp -s "$$tmp/wu.out" $(IRB)/mixin_reader_sides_unapplied.expected || { echo "inline-rbs-test: FAIL (mixin_reader_sides_unapplied output differs from CRuby)"; ok=0; }; \
	else echo "inline-rbs-test: FAIL (mixin_reader_sides_unapplied: C did not compile)"; ok=0; fi; \
	$(SPINEL) $(IRB)/reader_sides_agree.rb --strict-rbs -c --no-line-map -o "$$tmp/w.c" >"$$tmp/w.err" 2>&1 || { echo "inline-rbs-test: FAIL (reader_sides_agree: a class-method reader and an instance reader of one type were refused)"; sed -n 1,5p "$$tmp/w.err"; ok=0; }; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/w.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/wx" 2>/dev/null; then \
	  "$$tmp/wx" > "$$tmp/wx.out" 2>"$$tmp/wx.err"; rc=$$?; [ $$rc -eq 0 ] || { echo "inline-rbs-test: FAIL (reader_sides_agree exited $$rc; CRuby exits 0)"; ok=0; }; \
	  cmp -s "$$tmp/wx.out" $(IRB)/reader_sides_agree.expected || { echo "inline-rbs-test: FAIL (reader_sides_agree output differs from CRuby)"; ok=0; }; \
	else echo "inline-rbs-test: FAIL (reader_sides_agree: C did not compile)"; ok=0; fi; \
	if $(SPINEL) $(IRB)/strict_setter_class_side.rb --strict-rbs -c --no-line-map -o "$$tmp/w.c" >"$$tmp/w.err" 2>&1; then echo "inline-rbs-test: FAIL (strict_setter_class_side compiled)"; ok=0; fi; \
	grep -q -e 'strict_setter_class_side.rb:9: --strict-rbs:.*@items is declared Array\[String\] at .*strict_setter_class_side.rb:5 but this assigns Array\[Integer\]' "$$tmp/w.err" || { echo "inline-rbs-test: FAIL (strict_setter_class_side: the class object's writer was not checked against its declaration)"; sed -n 1,5p "$$tmp/w.err"; ok=0; }; \
	for g in mixin_hint_module_first mixin_hint_class_first; do \
	  $(SPINEL) $(IRB)/mixin_class_hint.rb --rbs $(IRB)/sig/$$g -c --no-line-map -o "$$tmp/h.c" 2>"$$tmp/h.err" || { echo "inline-rbs-test: FAIL ($$g: a class's --rbs signature beside the module's stopped the compile)"; sed -n 1,5p "$$tmp/h.err"; ok=0; }; \
	  if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/h.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/hx" 2>/dev/null; then \
	    "$$tmp/hx" > "$$tmp/hx.out" 2>"$$tmp/hx.err"; rc=$$?; [ $$rc -eq 0 ] || { echo "inline-rbs-test: FAIL ($$g: mixin_class_hint exited $$rc; CRuby exits 0)"; ok=0; }; \
	    cmp -s "$$tmp/hx.out" $(IRB)/mixin_class_hint.expected || { echo "inline-rbs-test: FAIL ($$g: mixin_class_hint output differs from CRuby)"; ok=0; }; \
	  else echo "inline-rbs-test: FAIL ($$g: mixin_class_hint: C did not compile)"; ok=0; fi; \
	done; \
	$(SPINEL) $(IRB)/mixin_per_class.rb --rbs $(IRB)/sig/mixin_per_class -c --no-line-map -o "$$tmp/p.c" 2>"$$tmp/p.err" || { echo "inline-rbs-test: FAIL (mixin_per_class: a --rbs signature for each including class stopped the compile)"; sed -n 1,5p "$$tmp/p.err"; ok=0; }; \
	if grep -vq '^Wrote ' "$$tmp/p.err"; then echo "inline-rbs-test: FAIL (mixin_per_class: the compile printed a diagnostic)"; sed -n 1,5p "$$tmp/p.err"; ok=0; fi; \
	grep -q 'float sp_Left_id(sp_Left \*self, sp_o*float lv_x)' "$$tmp/p.c" && grep -q 'sp_String \* sp_Right_id(sp_Right \*self, sp_String \* lv_x)' "$$tmp/p.c" || { echo "inline-rbs-test: FAIL (mixin_per_class: a class's signature did not stay on its own copy)"; grep '_id(.*;' "$$tmp/p.c" | head -4; ok=0; }; \
	if $(CC) -O0 -Ilib $(RBS_SEED_STRICT) "$$tmp/p.c" $(SP_RT_LIB) $(LDFLAGS) $(PLATFORM_LIBS) -lm -o "$$tmp/px" 2>/dev/null; then \
	  "$$tmp/px" > "$$tmp/px.out" 2>"$$tmp/px.err"; rc=$$?; [ $$rc -eq 0 ] || { echo "inline-rbs-test: FAIL (mixin_per_class exited $$rc; CRuby exits 0)"; ok=0; }; \
	  cmp -s "$$tmp/px.out" $(IRB)/mixin_per_class.expected || { echo "inline-rbs-test: FAIL (mixin_per_class output differs from CRuby)"; ok=0; }; \
	else echo "inline-rbs-test: FAIL (mixin_per_class: C did not compile)"; ok=0; fi; \
	for tp in mixin_include=14:twice mixin_extend=13:twice mixin_prepend=14:t mixin_req=10:twice; do \
	  t=$${tp%%=*}; pos=$${tp#*=}; \
	  if $(SPINEL) $(IRB)/$$t.rb -c --no-line-map -o "$$tmp/i.c" >"$$tmp/i.err" 2>&1; then echo "inline-rbs-test: FAIL ($$t: a false annotation on a mixed-in module's method compiled)"; ok=0; fi; \
	  grep -q "$$t.rb:$${pos%%:*}: .*contradicted: parameter n of $${pos##*:} " "$$tmp/i.err" || { echo "inline-rbs-test: FAIL ($$t: the annotation on $${pos##*:} was not applied and refused at line $${pos%%:*})"; sed -n 1,5p "$$tmp/i.err"; ok=0; }; \
	  if grep -q 'warning: inline RBS' "$$tmp/i.err"; then echo "inline-rbs-test: FAIL ($$t: an annotation that applies was reported as not applied)"; grep 'warning: inline RBS' "$$tmp/i.err"; ok=0; fi; \
	done; \
	if $(SPINEL) $(IRB)/mixin_include.rb --no-inline-rbs --rbs $(IRB)/sig/mixin_include -c --no-line-map -o "$$tmp/r.c" >"$$tmp/r.err" 2>&1; then echo "inline-rbs-test: FAIL (mixin_include: a false --rbs signature on a mixed-in module's method compiled)"; ok=0; fi; \
	grep -q "mixin_include.rb:14: .*contradicted: parameter n of twice " "$$tmp/r.err" || { echo "inline-rbs-test: FAIL (mixin_include: the --rbs signature on twice was not applied and refused at line 14)"; sed -n 1,5p "$$tmp/r.err"; ok=0; }; \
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
	for m in --dump-ast --emit-types --emit-rbs; do for tp in syntax_error_rbs=3:13; do \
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
	contradiction_param_reassign) \
	if $(SPINEL) $(IRB)/contradiction_param_reassign.rb -c --no-line-map -o "$$tmp/c.c" >"$$tmp/c.err" 2>&1; then echo "inline-rbs-test: FAIL (a parameter its annotation declares, reassigned another family's value, compiled)"; ok=0; \
	else grep -q "contradiction_param_reassign.rb:8: inline RBS annotation contradicted: parameter s is declared String at [^ ]*contradiction_param_reassign.rb:6 but this assigns Integer" "$$tmp/c.err" || { echo "inline-rbs-test: FAIL (an Integer assigned to an annotated String parameter was not reported as the annotation's)"; sed -n 1,5p "$$tmp/c.err"; ok=0; }; fi; \
	grep -q "contradiction_param_reassign.rb:14: inline RBS annotation contradicted: parameter s is declared String at [^ ]*contradiction_param_reassign.rb:12 but this assigns Foo" "$$tmp/c.err" || { echo "inline-rbs-test: FAIL (an object assigned to an annotated String parameter was not reported)"; sed -n 1,5p "$$tmp/c.err"; ok=0; }; \
	;; \
	contradiction_io_new) \
	if $(SPINEL) $(IRB)/contradiction_io_new.rb -c --no-line-map -o "$$tmp/c.c" >"$$tmp/c.err" 2>&1; then echo "inline-rbs-test: FAIL (a program class passed to an IO annotation compiled)"; ok=0; \
	else grep -q "contradiction_io_new.rb:16: inline RBS annotation contradicted: parameter io of initialize is declared IO at [^ ]*contradiction_io_new.rb:9 but this call passes Other" "$$tmp/c.err" || { echo "inline-rbs-test: FAIL (an IO annotation a program class contradicts was not reported as the annotation's)"; sed -n 1,5p "$$tmp/c.err"; ok=0; }; fi; \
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
	$(FINISH_TEST_RESULT)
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
#     a test opts out anything the scan does not see. The environment that a
#     bundled package reads for the program (optparse's POSIXLY_CORRECT, pp's
#     COLUMNS; RC_ENV there) is part of the fingerprint instead. A test without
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
# Older GNU Make runs $(shell ...) without the paths the Makefile exports
# to recipes. Fingerprint the paths the compiler and test program will use.
# Leave inherited paths alone: expanding $ORIGIN here would lose the dollar.
result_cache_path = $(if $(filter environment,$(origin $(1))),,$(1)='$(subst ','\'',$($(1)))')
result_cache_fp = $(shell RC_CC="$(CC)" $(call result_cache_path,LIBRARY_PATH) \
  $(call result_cache_path,LD_LIBRARY_PATH) tools/result_cache.sh fp $(1))
RESULT_CACHE_FP = $(if $(filter 0,$(GATE_CACHE)),off,$(eval RESULT_CACHE_FP := $(call result_cache_fp,$(SP_RT_LIB) $(SP_RT_MT_LIB) $(BUNDLED_NATIVE_OBJS) $(BUNDLED_NATIVE_MT_OBJS) $(SPINEL_TIMEOUT) -- pch $(PCH_ROOT) $(PCH_FLAGS)))$(RESULT_CACHE_FP))
# result-cache-env-test: a cached pass is not reused under another value of
# the environment a bundled package reads. Unset and set POSIXLY_CORRECT, and
# a COLUMNS, each give their own fingerprint; a variable no package reads
# leaves it alone. (An empty POSIXLY_CORRECT is not compared: macOS's /bin/sh,
# bash 3.2 in POSIX mode, rewrites any value to "y", and the tests it starts
# see that same "y".)
.PHONY: result-cache-env-test
result-cache-env-test: export LIBRARY_PATH := /_spinel_link$(if $(LIBRARY_PATH),:$(LIBRARY_PATH))
result-cache-env-test: export LD_LIBRARY_PATH := /_spinel_load$(if $(LD_LIBRARY_PATH),:$(LD_LIBRARY_PATH))
result-cache-env-test:
	@actual=$$(RC_CC="$(CC)" tools/result_cache.sh fp -- t) && [ "$$actual" = "$(call result_cache_fp,-- t)" ] || \
	  { echo "result-cache-env-test: FAIL (make and the recipe disagree on library paths)"; exit 1; }
	@fp() { env -u POSIXLY_CORRECT -u COLUMNS "$$@" sh tools/result_cache.sh fp -- t; }; \
	base=$$(fp) && on=$$(fp POSIXLY_CORRECT=1) && \
	cols=$$(fp COLUMNS=40) && other=$$(fp SPINEL_RESULT_CACHE_ENV_TEST=1) || { echo "result-cache-env-test: FAIL (fp failed)"; exit 1; }; \
	n=$$(printf '%s\n' "$$base" "$$on" "$$cols" | sort -u | wc -l); \
	if [ $$n -ne 3 ]; then echo "result-cache-env-test: FAIL (POSIXLY_CORRECT unset/set and COLUMNS share a fingerprint)"; exit 1; fi; \
	if [ "$$other" != "$$base" ]; then echo "result-cache-env-test: FAIL (an unrelated variable changed the fingerprint)"; exit 1; fi; \
	echo "result-cache-env-test: pass"
gate-props: result-cache-env-test
# The OpenSSL keg the Makefile finds with no brew on PATH (a `brew` that fails
# stands in for that), among empty kegs under two scratch prefixes, a and b:
# openssl@3, else the unversioned keg, else the last versioned one, else none.
# CC=false fails the bare probe, so the search runs on every host. Each case
# has a directory of its own: want CASE EXPECTED KEG...
OPENSSL_PREFIX_TEST_DIR = build/openssl-prefix-test
.PHONY: openssl-prefix-test
openssl-prefix-test:
	@d=$(CURDIR)/$(OPENSSL_PREFIX_TEST_DIR); mkdir -p $$d/bin && \
	printf '#!/bin/sh\nexit 1\n' > $$d/bin/brew && chmod +x $$d/bin/brew && \
	printf 'include Makefile\nopenssl-prefix-show:\n\t@echo "found:$$(OPENSSL_PREFIX)"\n' > $$d/show.mk && \
	want() { c=$$d/$$1; w=$${2:+$$c/$$2}; shift 2; mkdir -p $$c/a/opt $$c/b/opt; \
	  for k in "$$@"; do mkdir -p $$c/$$k; done; \
	  got=$$(env -u MAKEFLAGS -u MFLAGS -u MAKELEVEL -u TESTS PATH="$$d/bin:$$PATH" $(MAKE) -s -f $$d/show.mk \
	    CC=false HOMEBREW_PREFIXES="$$c/a $$c/b" openssl-prefix-show 2>/dev/null); \
	  if [ "$$got" != "found:$$w" ]; then echo "openssl-prefix-test: FAIL (kegs '$$*': $$got, want '$$w')"; exit 1; fi; }; \
	want none "" && \
	want three a/opt/openssl@3 a/opt/openssl@3 a/opt/openssl a/opt/openssl@4 && \
	want three-second b/opt/openssl@3 a/opt/openssl@4 b/opt/openssl@3 && \
	want plain a/opt/openssl a/opt/openssl a/opt/openssl@4 && \
	want versioned b/opt/openssl@4 b/opt/openssl@1.1 b/opt/openssl@4 && \
	echo "openssl-prefix-test: pass"
gate-props: openssl-prefix-test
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
# A test/<name>.rb without test/<name>.rb.expected fails, with the message
# tools/gate.rb check-range gives; a package test without one runs CRuby here.
# A test that does not build stays an ERR, and that message leads its build
# errors.
# One process answers a program's result-cache question, its key and whether
# that key has a stored pass (tools/result_key.c). In shell the same question
# is some twenty processes a program, most of what a cached test costs.
# Native Windows keeps the shell.
RESULT_KEY := $(if $(filter Windows_NT,$(OS))$(findstring -w64-mingw32-,$(CC)),,build/result-key)
RESULT_LOOKUP = $(if $(RESULT_KEY),$(RESULT_KEY) lookup,tools/result_cache.sh lookup)
$(RESULT_KEY): tools/result_key.c
	@mkdir -p $(@D)
	@d=$@.tmp.$$$$; trap 'rm -rf $$d' 0; mkdir $$d && \
	$(CC) $(CFLAGS) $< -o $$d/$(@F) && mv $$d/$(@F) $@
# result-key-test: result_key.c's key against result_cache.sh's, which defines
# it, on every 20th program (RESULT_KEY_TEST_PROGS names others).
RESULT_KEY_TEST_ALL = $(sort $(wildcard test/*.rb test/share/*.rb packages/*/test/*.rb))
RESULT_KEY_TEST_PROGS ?= $(foreach i,$(shell seq 1 20 $(words $(RESULT_KEY_TEST_ALL))),$(word $(i),$(RESULT_KEY_TEST_ALL)))
# A gate leg: the C key decides which cached passes a corpus run skips, so a
# drift from the shell's key would pass a program the tree no longer runs.
gate-props: result-key-test
.PHONY: result-key-test
result-key-test: $(RESULT_KEY)
	@if [ -z "$(RESULT_KEY)" ]; then echo "result-key-test: skipped (the shell answers on this host)"; else \
	  sh tools/result_key_test.sh $(RESULT_KEY) $(NPROC) $(RESULT_KEY_TEST_PROGS); fi
$(TEST_RESULT_DIR):
	@mkdir -p $@

# Raise the descriptor soft limit toward the hard one, best effort. A test
# that has to reach a descriptor past FD_SETSIZE (io_select_high_fd, #4314)
# cannot get there under a 1024 soft limit, and a shell that refuses the
# raise leaves the test to fall back to whatever it can open.
# Most outputs already match byte for byte with no stderr. Normalize CRLF
# only on the slow path, which also needs the normalized files for diffs.
# Elapsed seconds only order the next run. On Linux, shells without SECONDS
# can read the uptime directly. Keep both readings on the same clock.
define RUN_ONE_TEST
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
for suffix in diff cached plan err; do \
  if [ -e "$@.$$suffix" ] || [ -L "$@.$$suffix" ]; then rm -f "$@.diff" "$@.cached" "$@.plan" "$@.err"; break; fi; \
done; \
if [ -n "$${BASH_VERSION:-}" ] && [ -n "$${SECONDS:-}" ]; then clock=bash; t0=$$SECONDS; \
elif [ "$(TEST_HOST_OS)" = Linux ] && read -r t0 idle 2>/dev/null < /proc/uptime; then clock=uptime; \
else clock=date; t0=$$(date +%s); fi; \
noexp=""; \
case "$<" in test/*/*) ;; test/*) if [ ! -f "$<.expected" ]; then \
  noexp="$<: no $<.expected"; \
  if [ -f "$(<:.rb=.expected)" ]; then noexp="$$noexp; rename $(<:.rb=.expected): the harness reads only $<.expected"; fi; \
fi;; esac; \
ckey=""; hit=0; own=0; \
{ $(SPINEL) "$<" $(SP_OV_FLAG) $(TEST_PLAN_CHECK) -c --no-line-map -o "$$cfile" 2>"$$tmpdir/sperr"; sprc=$$?; \
  if [ -n "$(TEST_PLAN_CHECK)" ]; then { \
    while IFS= read -r line || [ -n "$${line:-}" ]; do \
      case "$$line" in plan-check:*) printf '%s: %s\n' "$<" "$$line";; esac; \
    done < "$$tmpdir/sperr"; \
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
  if [ "$${GATE_CACHE:-1}" != 0 ] && [ $$cacheable = 1 ] && [ -f "$<.expected" ]; then \
    $(RESULT_LOOKUP) "$$tmpdir/ckey" "$$tmpdir/chit" "$<" "$$cfile" \
      "$(RESULT_CACHE_FP)|$(RESULT_CACHE_HARNESS)|$(CC)|$(TEST_SINGLE_INVOKE)|$(CFLAGS) $$bigopt $(SP_OV_DEFINE) $$mtdef -Werror $(TEST_WARN_SUPPRESS) $(SEC_FLAGS) $(GEN_FLAGS) $$pchuse -Ilib|lib/sp_fiber_ext_begin.o $$natobjs lib/sp_fiber_ext_end.o $$rtlib lib/sp_fiber_text_end.o $(TEST_LDFLAGS) $(PLATFORM_LIBS) -lm $$mtld $$xlibs $(GC_FLAGS)|$(TIMEOUT10)" \
      "$<.expected" "$<.err.expected" "$<.args" "$<.stdin" 2>/dev/null && hit=1; \
    if [ -f "$$tmpdir/ckey" ]; then read -r ckey < "$$tmpdir/ckey"; fi; \
    if [ -n "$$ckey" ] && [ $$hit = 0 ]; then \
      if tools/result_cache.sh claim "$$ckey"; then own=1; \
      elif tools/result_cache.sh await "$$ckey" 2>/dev/null | grep -qx PASS; then hit=1; fi; \
    fi; \
  fi; \
  if [ $$hit = 1 ]; then \
    :; \
  elif [ -n "$(TEST_SINGLE_INVOKE)" ]; then \
    $(CC) $(CFLAGS) $$bigopt $(SP_OV_DEFINE) $$mtdef -Werror $(TEST_WARN_SUPPRESS) $(SEC_FLAGS) $(GEN_FLAGS) $$pchuse -Ilib $$cextinc "$$cfile" lib/sp_fiber_ext_begin.o $$natobjs lib/sp_fiber_ext_end.o $$rtlib lib/sp_fiber_text_end.o $(TEST_LDFLAGS) $(PLATFORM_LIBS) -lm $$mtld $$xlibs $(GC_FLAGS) -o "$$bin" 2>>"$$tmpdir/ccerr"; \
  else \
    $(CC) $(CFLAGS) $$bigopt $(SP_OV_DEFINE) $$mtdef -Werror $(TEST_WARN_SUPPRESS) $(SEC_FLAGS) $(GEN_FLAGS) $$pchuse -Ilib $$cextinc -c "$$cfile" -o "$$cfile.o" 2>>"$$tmpdir/ccerr" && \
    $(CC) $(CFLAGS) "$$cfile.o" lib/sp_fiber_ext_begin.o $$natobjs lib/sp_fiber_ext_end.o $$rtlib lib/sp_fiber_text_end.o $(TEST_LDFLAGS) $(PLATFORM_LIBS) -lm $$mtld $$xlibs $(GC_FLAGS) -o "$$bin" 2>>"$$tmpdir/ccerr"; \
  fi; }; \
built=$$?; \
if [ $$built -eq 0 ] && [ $$hit = 1 ]; then \
  echo PASS > "$@"; : > "$@.cached"; \
  if [ -t 1 ]; then printf .; fi; \
elif [ $$built -eq 0 ] && [ -n "$$noexp" ]; then \
  echo FAIL > "$@"; \
  printf '%s\n' "$$noexp" > "$@.diff"; \
  if [ -t 1 ]; then printf F; fi; \
elif [ $$built -eq 0 ]; then \
  if [ -f "$<.expected" ]; then \
    exp_src="$<.expected"; \
  else \
    exp_src="$$exp"; \
    $(TIMEOUT10) $(REF_RUBY) "$<" $$args <"$$stdinf" >"$$exp" 2>/dev/null; \
    ruby_rc=$$?; \
    if [ $$ruby_rc -ne 0 ] && [ "$(REF_RUBY)" != "ruby" ]; then \
      $(TIMEOUT10) ruby "$<" $$args <"$$stdinf" >"$$exp" 2>/dev/null; \
    fi; \
  fi; \
  $(TIMEOUT10) "$$bin" $$args <"$$stdinf" >"$$act" 2>"$$acterr"; run_rc=$$?; \
  matched=0; \
  if [ "$$run_rc" -lt 129 ] && [ ! -f "$<.err.expected" ] && [ ! -s "$$acterr" ] && cmp -s "$$exp_src" "$$act"; then \
    matched=1; \
  else \
    $(STRIP_CR) "$$exp_src" >"$$exp.n"; \
    $(STRIP_CR) "$$act" >"$$act.n"; \
    $(STRIP_CR) "$$acterr" >"$$acterr.n"; \
    if [ -f "$<.err.expected" ]; then \
      $(STRIP_CR) "$<.err.expected" >"$$experr.n"; \
    else \
      : > "$$experr.n"; \
    fi; \
    if cmp -s "$$exp.n" "$$act.n" && cmp -s "$$experr.n" "$$acterr.n" && [ "$$run_rc" -lt 129 ]; then matched=1; fi; \
  fi; \
  if [ $$matched = 1 ]; then \
    echo PASS > "$@"; \
    if [ -n "$$ckey" ]; then tools/result_cache.sh put-pass "$$ckey"; fi; \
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
  { if [ -n "$$noexp" ]; then printf '%s\n' "$$noexp"; fi; \
    cat "$$tmpdir/sperr" "$$tmpdir/ccerr" 2>/dev/null; } > "$@.err"; \
  if [ -t 1 ]; then printf E; fi; \
fi; \
if [ $$own = 1 ]; then tools/result_cache.sh release "$$ckey"; fi; \
if [ $$hit = 0 ]; then \
  case $$clock in \
    bash) t1=$$SECONDS;; \
    uptime) read -r t1 idle 2>/dev/null < /proc/uptime || t1=;; \
    date) t1=$$(date +%s);; \
  esac; \
  if [ -n "$$t0" ] && [ -n "$$t1" ]; then \
    { [ -d $(TEST_TIME_DIR) ] || mkdir -p $(TEST_TIME_DIR); } && echo $$(($${t1%%.*} - $${t0%%.*})) > $(TEST_TIME_DIR)/$(notdir $@); \
  fi; \
fi; \
rm -f "$$cfile" "$$cfile.o"; \
rm -rf "$$tmpdir"
endef

# Per-package test rules (one pattern rule per bundled package: GNU Make
# patterns allow a single %, so the package name is fixed per rule).
define PKG_TEST_RULE
$(TEST_RESULT_DIR)/pkg.$(1).%.ok: packages/$(1)/test/%.rb $$(SP_RT_LIB) $$(SP_RT_MT_LIB) $$(SP_TEXT_MARK_OBJS) $$(BUNDLED_NATIVE_OBJS) $$(BUNDLED_NATIVE_MT_OBJS) $$(BUNDLED_CEXT_STAMPS) $$(TEST_PCHS) | $$(SPINEL) $$(SPINEL_TIMEOUT) $$(RESULT_KEY) $$(TEST_RESULT_DIR)
	$$(RUN_ONE_TEST)
endef
$(foreach d,$(wildcard packages/*/test),$(eval $(call PKG_TEST_RULE,$(patsubst packages/%/test,%,$(d)))))

$(TEST_RESULT_DIR)/%.ok: test/%.rb $(SP_RT_LIB) $(SP_RT_MT_LIB) $(SP_TEXT_MARK_OBJS) $(SP_RT_NOGC_LIB) $(SP_RT_MT_NOGC_LIB) $(BUNDLED_NATIVE_OBJS) $(BUNDLED_NATIVE_MT_OBJS) $(TEST_PCHS) | $(SPINEL) $(SPINEL_TIMEOUT) $(RESULT_KEY) $(TEST_RESULT_DIR)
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
	  $(STRIP_CR) $@.tmp > $@; rm -f $@.tmp; echo "regen $@"; \
	fi

# Regenerate $@ from the reference Ruby (falling back to a system ruby); $1 is
# the redirection selecting which stream to capture into $@.tmp. A failing
# oracle is skipped so a stale snapshot is kept rather than clobbered, and so
# is a test whose first five lines say `# spinel: not-cruby` (tools/gate.rb).
define regen-snapshot
@if head -n 5 $< | grep -q '^# spinel: not-cruby'; then \
  echo "regen-expected: $< is not-cruby; keeping $@" >&2; exit 0; \
fi; \
args=""; \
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
  $(STRIP_CR) $@.tmp > $@; rm -f $@.tmp; \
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

bench: $(SPINEL) $(SP_RT_LIB) $(SP_RT_MT_LIB) $(SP_TEXT_MARK_OBJS) $(SPINEL_TIMEOUT)
	@if [ -z "$(TIMEOUT_BIN)" ]; then echo "Note: no 'timeout' command found; running without time limits."; fi
	@rm -rf build/bench-results; mkdir -p build/bench-results
	@ls benchmark/*.rb | xargs -P $(BENCH_PJOBS) -n 1 sh -c '\
	  f="$$1"; bn=$${f##*/}; bn=$${bn%.rb}; d=build/bench-results; res="$$d/$$bn.res"; \
	  c="$$d/$$bn.c"; o="$$d/$$bn.o"; bin="$$d/$$bn.bin"; exp="$$d/$$bn.exp"; act="$$d/$$bn.act"; \
	  mtdef=""; rtlib="$(SP_RT_LIB)"; natobjs="$(BUNDLED_NATIVE_OBJS)"; mtld=""; \
	  if $(TIMEOUT10) $(SPINEL) "$$f" -c --no-line-map -o "$$c" 2>/dev/null; then \
	    if grep -q SPINEL_USES_THREADS "$$c"; then \
	      mtdef="$(MT_DEF)"; rtlib="$(SP_RT_MT_LIB)"; natobjs="$(BUNDLED_NATIVE_MT_OBJS)"; mtld="-lpthread"; \
	    fi; \
	  fi; \
	  if [ -f "$$c" ] \
	     && $(CC) $(CFLAGS) $$mtdef -Werror $(TEST_WARN_SUPPRESS) $(SEC_FLAGS) $(GEN_FLAGS) -Ilib -c "$$c" -o "$$o" 2>/dev/null \
	     && $(CC) $(CFLAGS) "$$o" lib/sp_fiber_ext_begin.o $$natobjs lib/sp_fiber_ext_end.o $$rtlib lib/sp_fiber_text_end.o $(LDFLAGS) $(PLATFORM_LIBS) -lm $$mtld $(GC_FLAGS) -o "$$bin" 2>/dev/null; then \
	    if [ -f "$$f.expected" ]; then cp "$$f.expected" "$$exp" 2>"$$exp.err"; rc=$$?; \
	    else $(TIMEOUT60) $(REF_RUBY) "$$f" >"$$exp" 2>"$$exp.err"; rc=$$?; \
	      if [ $$rc -ne 0 ] && [ "$(REF_RUBY)" != "ruby" ]; then $(TIMEOUT60) ruby "$$f" >"$$exp" 2>"$$exp.err"; rc=$$?; fi; \
	    fi; \
	    if [ $$rc -eq 124 ]; then echo SKIP >"$$res"; \
	    else $(TIMEOUT60) "$$bin" >"$$act" 2>"$$act.err"; run_rc=$$?; \
	      $(STRIP_CR) "$$exp" >"$$exp.n"; $(STRIP_CR) "$$act" >"$$act.n"; \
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
	  bn=$${r##*/}; bn=$${bn%.res}; s=$$(head -1 "$$r"); \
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
