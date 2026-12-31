#!/bin/sh
# Run one corpus or package test (`mk/test.mk` `%.ok` rules).
#
# Usage: tools/run_one_test.sh <src.rb> <out.ok>
# Expects build configuration variables from mk/test.mk in the environment.

set -u

# Mirrors TEST_LOCAL_CFLAGS in mk/test.mk (verified by test-pch-flags-check).
is_local_cflag() {
  case "$1" in
    -O|-O[0-3]|-Og|-Os|-Oz|-Ofast|\
    -g|-g[0-3]|-D?*|-U?*|-std=*|-Wall|-Wextra|-Werror|-Werror=*|-Wno-*|\
    -ffp-contract=*|-fbracket-depth=*|-ffunction-sections|-fdata-sections|\
    -fno-tree-sra|-fno-tree-dce|-fno-delete-null-pointer-checks|-Ilib/win32|\
    -m32|-msse2|-mfpmath=*|-mcmodel=*) return 0 ;;
    *) return 1 ;;
  esac
}

is_indirect_opt() {
  case "$1" in
    @*|--*|-specs|-specs=*|\
    -I*|-F*|-i*|-vfsoverlay*|--sysroot*|-resource-dir*|-B*|\
    -fmodule-file*|-fmodule-map-file*|-Xclang|-Xpreprocessor|-Xlinker|-Wp,*) return 0 ;;
    *) return 1 ;;
  esac
}

if [ "${1:-}" = "--check-local-cflag" ]; then
  is_local_cflag "${2:-}"
  exit $?
fi

src=$1
okfile=$2

# Raise the descriptor soft limit toward the hard one, best effort. A test
# that has to reach a descriptor past FD_SETSIZE (io_select_high_fd, #4314)
# cannot get there under a 1024 soft limit, and a shell that refuses the
# raise leaves the test to fall back to whatever it can open.
ulimit -n 4096 2>/dev/null || true

# Clang recurses into nested expressions, and a program nested a few hundred
# deep (rescue_modifiers_nested_deep) needs more than macOS's 8 MB stack to
# compile. The compiler alone gets it: the test runs on the usual one.
cc_stack() {
  case "$(ulimit -s)" in
    unlimited) ;;
    *) [ "$(ulimit -s)" -ge 16384 ] || ulimit -S -s 16384 2>/dev/null || true ;;
  esac
}

TMPBASE="${TMPDIR:-/tmp}"
TMPBASE="${TMPBASE%/}"
tmpdir=$(mktemp -d "${TMPBASE}/spinel-test.XXXXXX") || exit 1
cfile="${okfile%.ok}.c"
bin="$tmpdir/test_bin"
exp="$tmpdir/expected"
act="$tmpdir/actual"
experr="$tmpdir/experr"
acterr="$tmpdir/acterr"
ckey=""
own=0

cleanup() {
  if [ "$own" = 1 ] && [ -n "$ckey" ]; then
    tools/result_cache.sh release "$ckey" 2>/dev/null || true
    own=0
  fi
  rm -f "$cfile" "$cfile.o"
  rm -rf "$tmpdir"
}
trap 'cleanup' EXIT
trap 'cleanup; trap - EXIT; exit 130' INT
trap 'cleanup; trap - EXIT; exit 143' TERM

CR=$(printf '\r')
strip_cr() { LC_ALL=C sed "s/${CR}\$//" "$1"; }

args=""
if [ -f "$src.args" ]; then args=$(cat "$src.args"); fi
stdinf=/dev/null
if [ -f "$src.stdin" ]; then stdinf="$src.stdin"; fi

for suffix in diff cached plan err; do
  if [ -e "$okfile.$suffix" ] || [ -L "$okfile.$suffix" ]; then
    rm -f "$okfile.diff" "$okfile.cached" "$okfile.plan" "$okfile.err"
    break
  fi
done

if [ -n "${BASH_VERSION:-}" ] && [ -n "${SECONDS:-}" ]; then
  clock=bash; t0=$SECONDS
elif [ "$TEST_HOST_OS" = Linux ] && read -r t0 idle 2>/dev/null < /proc/uptime; then
  clock=uptime
else
  clock=date; t0=$(date +%s)
fi

noexp=""
case "$src" in
  test/*/*) ;;
  test/*)
    if [ ! -f "$src.expected" ]; then
      noexp="$src: no $src.expected"
      if [ -f "${src%.rb}.expected" ]; then
        noexp="$noexp; rename ${src%.rb}.expected: the harness reads only $src.expected"
      fi
    fi
    ;;
esac

hit=0
# shellcheck disable=SC2086
{ "$SPINEL" "$src" $SP_OV_FLAG $TEST_PLAN_CHECK -c --no-line-map -o "$cfile" 2>"$tmpdir/sperr"; sprc=$?
  if [ -n "$TEST_PLAN_CHECK" ]; then
    {
      while IFS= read -r line || [ -n "${line:-}" ]; do
        case "$line" in plan-check:*) printf '%s: %s\n' "$src" "$line" ;; esac
      done < "$tmpdir/sperr"
      [ "$sprc" -eq 0 ] || echo "$src: plan-check-exit: $sprc"
    } > "$okfile.plan"
  fi
  [ "$sprc" -eq 0 ]
} && \
perl tools/test_c_metadata.pl < "$cfile" > "$tmpdir/cmeta" && \
{ read -r pch_variant large threaded cext nogc && \
  IFS= read -r xlibs && IFS= read -r xobjs; } < "$tmpdir/cmeta" && \
{
  pchdir="$PCH_ROOT/$pch_variant"
  pchuse=""
  if [ "$pch_variant" != textual ] && [ -f "$pchdir/spinel_rt.h.gch" ]; then
    if [ "$CC_KIND" = clang ]; then
      pchuse="-include-pch $pchdir/spinel_rt.h.gch"
    else
      pchuse="-I$pchdir"
    fi
  fi
  keep=""
  for o in $xobjs; do
    case " $BUNDLED_NATIVE_OBJS " in *" $o "*) ;; *) keep="$keep $o" ;; esac
  done
  xobjs="$keep"

  bigopt=""
  if [ "$large" = 1 ]; then bigopt="-O0"; fi
  if [ -f "$src.opt" ]; then bigopt=$(cat "$src.opt"); fi
  if [ -n "$bigopt" ] && [ "$bigopt" != "$TEST_PCH_OPT" ]; then pchuse=""; fi

  mtdef=""
  rtlib="$SP_RT_LIB"
  natobjs="$BUNDLED_NATIVE_OBJS"
  mtld=""
  if [ "$threaded" = 1 ]; then
    mtdef="$MT_DEF"
    rtlib="$SP_RT_MT_LIB"
    natobjs="$BUNDLED_NATIVE_MT_OBJS"
    mtld="-lpthread"
    pchuse=""
    mtobjs=""
    for o in $xobjs; do
      m="${o%.a}_mt.a"
      [ -f "$m" ] && o="$m"
      mtobjs="$mtobjs $o"
    done
    xobjs="$mtobjs"
  fi

  cextinc=""
  if [ "$cext" = 1 ]; then
    rtlib=$(printf '%s\n' "$rtlib" | sed 's|libspinel_rt|libspinel_cext_rt|')
    pchuse=""
    cextinc="-Iinclude"
  elif [ "$nogc" = 1 ]; then
    rtlib=$(printf '%s\n' "$rtlib" | sed 's|\.a$|_nogc.a|')
    pchuse=""
  fi
  xlibs="$xobjs $xlibs"

  cacheable=1
  if [ -z "$TEST_PCH_KEY" ]; then pchuse=""; cacheable=0; fi
  for arg in $bigopt; do
    is_local_cflag "$arg" || { pchuse=""; cacheable=0; }
  done
  for arg in $TEST_LDFLAGS $xlibs $GC_FLAGS; do
    if is_indirect_opt "$arg"; then
      pchuse=""; cacheable=0
    else
      case "$arg" in
        -Wl,-rpath,@loader_path|-Wl,-rpath,@loader_path/*|-Wl,-rpath,@executable_path|-Wl,-rpath,@executable_path/*)
          case "$arg" in
            -Wl,-rpath,@*,*) cacheable=0 ;;
            *) [ "$TEST_HOST_OS" = Darwin ] || cacheable=0 ;;
          esac ;;
        -l:*|-l*/*) cacheable=0 ;;
        -l?*|-L?*|-fuse-ld=bfd|-fuse-ld=gold|-fuse-ld=lld|-fuse-ld=mold) ;;
        -static) [ -z "$TEST_SINGLE_INVOKE" ] || pchuse="" ;;
        -Wl,-dead_strip|-Wl,--gc-sections|-Wl,--no-gc-sections|-Wl,--as-needed|-Wl,--no-as-needed|-Wl,--stack,8388608) ;;
        -Wl,*) cacheable=0 ;;
        *) cacheable=0; [ -z "$TEST_SINGLE_INVOKE" ] || pchuse="" ;;
      esac
    fi
  done

  if [ "${GATE_CACHE:-1}" != 0 ] && [ "$cacheable" = 1 ] && [ -f "$src.expected" ]; then
    # shellcheck disable=SC2086
    $RESULT_LOOKUP "$tmpdir/ckey" "$tmpdir/chit" "$src" "$cfile" \
      "$RESULT_CACHE_FP|$RESULT_CACHE_HARNESS|$CC|$TEST_SINGLE_INVOKE|$CFLAGS $bigopt $SP_OV_DEFINE $mtdef -Werror $TEST_WARN_SUPPRESS $SEC_FLAGS $GEN_FLAGS $pchuse -Ilib|lib/sp_fiber_ext_begin.o $natobjs lib/sp_fiber_ext_end.o $rtlib lib/sp_fiber_text_end.o $TEST_LDFLAGS $PLATFORM_LIBS -lm $mtld $xlibs $GC_FLAGS|$TIMEOUT10" \
      "$src.expected" "$src.err.expected" "$src.args" "$src.stdin" 2>/dev/null && hit=1
    if [ -f "$tmpdir/ckey" ]; then read -r ckey < "$tmpdir/ckey"; fi
    if [ -n "$ckey" ] && [ "$hit" = 0 ]; then
      if tools/result_cache.sh claim "$ckey"; then
        own=1
      elif tools/result_cache.sh await "$ckey" 2>/dev/null | grep -qx PASS; then
        hit=1
      fi
    fi
  fi

  if [ "$hit" = 1 ]; then
    :
  elif [ -n "$TEST_SINGLE_INVOKE" ]; then
    # shellcheck disable=SC2086
    ( cc_stack; exec $CC $CFLAGS $bigopt $SP_OV_DEFINE $mtdef -Werror $TEST_WARN_SUPPRESS $SEC_FLAGS $GEN_FLAGS $pchuse -Ilib $cextinc \
      "$cfile" lib/sp_fiber_ext_begin.o $natobjs lib/sp_fiber_ext_end.o $rtlib lib/sp_fiber_text_end.o \
      $TEST_LDFLAGS $PLATFORM_LIBS -lm $mtld $xlibs $GC_FLAGS -o "$bin" ) 2>>"$tmpdir/ccerr"
  else
    # shellcheck disable=SC2086
    ( cc_stack; exec $CC $CFLAGS $bigopt $SP_OV_DEFINE $mtdef -Werror $TEST_WARN_SUPPRESS $SEC_FLAGS $GEN_FLAGS $pchuse -Ilib $cextinc \
      -c "$cfile" -o "$cfile.o" ) 2>>"$tmpdir/ccerr" && \
    $CC $CFLAGS "$cfile.o" lib/sp_fiber_ext_begin.o $natobjs lib/sp_fiber_ext_end.o $rtlib lib/sp_fiber_text_end.o \
      $TEST_LDFLAGS $PLATFORM_LIBS -lm $mtld $xlibs $GC_FLAGS -o "$bin" 2>>"$tmpdir/ccerr"
  fi
}
built=$?

if [ "$built" -eq 0 ] && [ "$hit" = 1 ]; then
  echo PASS > "$okfile"
  : > "$okfile.cached"
  if [ -t 1 ]; then printf .; fi
elif [ "$built" -eq 0 ] && [ -n "$noexp" ]; then
  echo FAIL > "$okfile"
  printf '%s\n' "$noexp" > "$okfile.diff"
  if [ -t 1 ]; then printf F; fi
elif [ "$built" -eq 0 ]; then
  if [ -f "$src.expected" ]; then
    exp_src="$src.expected"
  else
    exp_src="$exp"
    # shellcheck disable=SC2086
    $TIMEOUT10 $REF_RUBY "$src" $args <"$stdinf" >"$exp" 2>/dev/null
    ruby_rc=$?
    if [ "$ruby_rc" -ne 0 ] && [ "$REF_RUBY" != "ruby" ]; then
      # shellcheck disable=SC2086
      $TIMEOUT10 ruby "$src" $args <"$stdinf" >"$exp" 2>/dev/null
    fi
  fi
  # shellcheck disable=SC2086
  $TIMEOUT10 "$bin" $args <"$stdinf" >"$act" 2>"$acterr"
  run_rc=$?
  matched=0
  if [ "$run_rc" -lt 129 ] && [ ! -f "$src.err.expected" ] && [ ! -s "$acterr" ] && cmp -s "$exp_src" "$act"; then
    matched=1
  else
    strip_cr "$exp_src" >"$exp.n"
    strip_cr "$act" >"$act.n"
    strip_cr "$acterr" >"$acterr.n"
    if [ -f "$src.err.expected" ]; then
      strip_cr "$src.err.expected" >"$experr.n"
    else
      : > "$experr.n"
    fi
    if cmp -s "$exp.n" "$act.n" && cmp -s "$experr.n" "$acterr.n" && [ "$run_rc" -lt 129 ]; then
      matched=1
    fi
  fi
  if [ "$matched" = 1 ]; then
    echo PASS > "$okfile"
    if [ -n "$ckey" ]; then tools/result_cache.sh put-pass "$ckey"; fi
    if [ -t 1 ]; then printf .; fi
  else
    echo FAIL > "$okfile"
    {
      if [ "$run_rc" -eq 124 ]; then
        echo "=== timed out: 10 s of CPU, or the clock backstop of 60 s (the output below is partial) ==="
      fi
      if [ "$run_rc" -ge 129 ]; then
        echo "=== killed by signal $((run_rc - 128)) (a program that dies by a signal fails, whatever it printed) ==="
      fi
      echo "=== stdout diff (expected vs actual) ==="
      diff -u "$exp.n" "$act.n" || true
      echo "=== stderr diff (expected vs actual) ==="
      diff -u "$experr.n" "$acterr.n" || true
    } > "$okfile.diff" 2>&1
    if [ -t 1 ]; then printf F; fi
  fi
else
  echo ERR > "$okfile"
  {
    if [ -n "$noexp" ]; then printf '%s\n' "$noexp"; fi
    cat "$tmpdir/sperr" "$tmpdir/ccerr" 2>/dev/null
  } > "$okfile.err"
  if [ -t 1 ]; then printf E; fi
fi

if [ "$own" = 1 ]; then
  tools/result_cache.sh release "$ckey"
  own=0
fi

if [ "$hit" = 0 ]; then
  case "$clock" in
    bash) t1=$SECONDS ;;
    uptime) read -r t1 idle 2>/dev/null < /proc/uptime || t1= ;;
    date) t1=$(date +%s) ;;
  esac
  if [ -n "${t0:-}" ] && [ -n "${t1:-}" ]; then
    { { [ -d "$TEST_TIME_DIR" ] || mkdir -p "$TEST_TIME_DIR"; } && \
      echo $((${t1%%.*} - ${t0%%.*})) > "$TEST_TIME_DIR/${okfile##*/}"; } 2>/dev/null || true
  fi
fi
exit 0
