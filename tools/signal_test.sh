#!/bin/sh
# Signal delivery and SIGINT poll-point tests (`make signal-default-test` and
# `make signal-safe-test`).
#
# Usage: sh tools/signal_test.sh [default|safe]

set -u

SPINEL="${SPINEL:-bin/spinel}"
SPINEL_TIMEOUT="${SPINEL_TIMEOUT:-build/spinel-timeout}"
if [ -z "${TIMEOUT10:-}" ]; then
  TIMEOUT10='"$SPINEL_TIMEOUT" 10'
fi
TMPBASE="${TMPDIR:-/tmp}"
TMPBASE="${TMPBASE%/}"

mode=${1:-default}

case "$mode" in
  default)
    tmp=$(mktemp -d "${TMPBASE}/spinel-sigdef.XXXXXX") || exit 1
    trap 'rm -rf "$tmp"' EXIT
    trap 'rm -rf "$tmp"; trap - EXIT; exit 130' INT
    trap 'rm -rf "$tmp"; trap - EXIT; exit 143' TERM
    ok=1

    # check_case <file> <out_name> <compile_lbl> <want_line> <fail_msg> [multiline]
    check_case() {
      _src=$1 _bin=$2 _lbl=$3 _want=$4 _msg=$5 _ml=${6:-0}
      "$SPINEL" "$_src" -o "$tmp/$_bin" >/dev/null 2>&1 || {
        echo "signal-default-test: FAIL (compile $_lbl)"
        ok=0
        return
      }
      [ "$ok" -eq 1 ] || return
      if [ "$_ml" = 1 ]; then
        _got=$(eval "$TIMEOUT10 \"\$tmp/\$_bin\"" 2>/dev/null | tr '\n' ' ')
      else
        _got=$(eval "$TIMEOUT10 \"\$tmp/\$_bin\"" 2>/dev/null)
      fi
      [ "$_got" = "$_want" ] || { echo "signal-default-test: FAIL ($_msg)"; ok=0; }
    }

    "$SPINEL" test/signal/interrupt_unrescued.rb -o "$tmp/iu" >/dev/null 2>&1 || {
      echo "signal-default-test: FAIL (compile)"; ok=0
    }
    if [ "$ok" -eq 1 ]; then
      "$tmp/iu" > "$tmp/out" 2>/dev/null
      rc=$?
      [ "$rc" -eq 130 ] || { echo "signal-default-test: FAIL (exit $rc, want 130: ended by SIGINT)"; ok=0; }
      [ "$(cat "$tmp/out")" = "ensure ran" ] || { echo "signal-default-test: FAIL (the ensure did not run, or the program went on)"; ok=0; }
    fi

    check_case test/signal/interrupt_tight_loop.rb tl "tight loop" \
      "loop interrupted" \
      "a SIGINT did not reach a loop with no call: #9222's poll"
    check_case test/signal/interrupt_pure_iterator.rb pi "pure iterator" \
      "each interrupted times interrupted " \
      "a SIGINT did not reach a counting iterator with a pure block" 1
    check_case test/signal/interrupt_chunked_store.rb cs "chunked store" \
      "ivar advanced struct advanced attr advanced cell advanced ivar pair in step " \
      "a rescue of a SIGINT in a scalar loop read a store from before the loop: chunked loop" 1
    check_case test/signal/interrupt_rescue_locals.rb rl "rescue locals" \
      "while in step def rescue in step ensure in step rescue => e passed it on nested while in step nested times in step else in step " \
      "a rescue of a SIGINT in a scalar loop saw a pass half done: poll_rescue_frame" 1

    "$SPINEL" test/signal/trap_pure_loop.rb -o "$tmp/tp" >/dev/null 2>&1 || {
      echo "signal-default-test: FAIL (compile trap pure loop)"; ok=0
    }
    if [ "$ok" -eq 1 ]; then
      eval "$TIMEOUT10 \"\$tmp/tp\"" > "$tmp/tp.out" 2>/dev/null
      rc=$?
      [ "$rc" -eq 0 ] && [ "$(tr '\n' ' ' < "$tmp/tp.out")" = "while stopped method stopped times stopped recursion stopped nest stopped " ] || {
        echo "signal-default-test: FAIL (a trap's proc did not run in a loop that computes only on scalars: it runs at a poll; exit $rc)"
        ok=0
      }
    fi

    check_case test/signal/interrupt_recursion.rb ir "recursion" \
      "recursion interrupted" \
      "a SIGINT did not reach a recursion with no loop: the call graph lost its cycle, #9377"
    check_case test/signal/interrupt_initialize_recursion.rb iir "initialize recursion" \
      "recursion interrupted" \
      "a SIGINT did not reach a recursion through new: the call graph lost the edge from new to initialize"
    check_case test/signal/interrupt_class_value_new.rb icv "class value new" \
      "recursion interrupted" \
      "a SIGINT did not reach a recursion through new on a class value: the call graph lost the edge to every initialize"
    check_case test/signal/interrupt_super_new_recursion.rb isn "super new recursion" \
      "recursion interrupted" \
      "a SIGINT did not reach a recursion through a program new's super"
    check_case test/signal/interrupt_mixed_new_recursion.rb imn "mixed new recursion" \
      "recursion interrupted" \
      "a SIGINT did not reach a recursion through new on a class value that may take the builtin new: the call graph lost the edge to its initialize"
    check_case test/signal/interrupt_dynamic_call.rb idc "dynamic call" \
      "dynamic call interrupted" \
      "a SIGINT did not reach a recursion through a proc's call made in a spliced yielder"

    if [ "$ok" -eq 1 ]; then echo "signal-default-test: pass"; else exit 1; fi
    ;;
  safe)
    tmp=$(mktemp -d "${TMPBASE}/spinel-sigsafe.XXXXXX") || exit 1
    w_pid= p_pid=
    cleanup_safe() {
      [ -n "$p_pid" ] && { kill -9 "$p_pid" 2>/dev/null || :; wait "$p_pid" 2>/dev/null || :; }
      [ -n "$w_pid" ] && { kill "$w_pid" 2>/dev/null || :; wait "$w_pid" 2>/dev/null || :; }
      rm -rf "$tmp"
    }
    trap 'cleanup_safe' EXIT
    trap 'cleanup_safe; trap - EXIT; exit 130' INT
    trap 'cleanup_safe; trap - EXIT; exit 143' TERM
    ok=1

    "$SPINEL" test/signal/interrupt_allocating.rb -o "$tmp/ia" >/dev/null 2>&1 || {
      echo "signal-safe-test: FAIL (compile)"; ok=0
    }
    if [ "$ok" -eq 1 ]; then
      i=1
      while [ "$i" -le 20 ]; do
        [ "$("$SPINEL_TIMEOUT" 20 "$tmp/ia" 2>&1 | tr '\n' ' ')" = "rescued 5001 ensure 4892 " ] || {
          echo "signal-safe-test: FAIL (run $i)"; ok=0; break
        }
        i=$((i + 1))
      done
    fi

    printf 'begin; gets; rescue Interrupt; puts "gets interrupted"; end\n' > "$tmp/g.rb"
    if "$SPINEL" "$tmp/g.rb" -o "$tmp/g" >/dev/null 2>&1 && mkfifo "$tmp/ff"; then
      sleep 30 > "$tmp/ff" &
      w_pid=$!
      "$tmp/g" < "$tmp/ff" > "$tmp/g.out" 2>&1 &
      p_pid=$!
      sleep 0.3
      kill -INT "$p_pid" 2>/dev/null || :
      k=1
      while [ "$k" -le 10 ]; do
        kill -0 "$p_pid" 2>/dev/null || break
        sleep 0.2
        k=$((k + 1))
      done
      kill -9 "$p_pid" 2>/dev/null || :
      kill "$w_pid" 2>/dev/null || :
      wait "$p_pid" 2>/dev/null || :
      wait "$w_pid" 2>/dev/null || :
      p_pid= w_pid=
      [ "$(cat "$tmp/g.out")" = "gets interrupted" ] || {
        echo "signal-safe-test: FAIL (a SIGINT did not leave a gets blocked on a pipe)"; ok=0
      }
    else
      echo "signal-safe-test: FAIL (compile gets interrupt test)"; ok=0
    fi
    if [ "$ok" -eq 1 ]; then echo "signal-safe-test: pass"; else exit 1; fi
    ;;
  *)
    echo "usage: $0 [default|safe]" >&2
    exit 2
    ;;
esac
