#!/bin/sh
# A C function's :str argument borrowed beside an operand that runs code is
# read last (mark_native_str_operands, raw_late): a variadic operand runs in a
# temp ahead of the call too, so the C function reads the String it grew, and
# the answer does not hang on the C compiler's order of arguments. Checks the
# generated C, then the program's output. Run from the Spinel root.
set -eu
SPINEL=${SPINEL:-bin/spinel}
mkdir -p build
tmp=$(mktemp -d build/ffi-str-borrow-vararg.XXXXXX)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

cat > "$tmp/v.rb" <<'RB'
module LibC
  ffi_func :printf, [:str, :varargs], :int
end
def grow(s)
  s << "zz\n"
  s.bytesize
end
fm = +"%d:"
fm2 = fm
fm2 << ""
LibC.printf(fm, grow(fm))
RB
"$SPINEL" "$tmp/v.rb" -c --no-line-map -o "$tmp/v.c" > "$tmp/c.log" 2>&1 ||
  { tail -n 5 "$tmp/c.log" >&2; echo "ffi-str-borrow-vararg-test: FAIL (did not compile)" >&2; exit 1; }
line=$(grep 'printf(sp_strbuf_read(lv_fm)' "$tmp/v.c" || true)
[ -n "$line" ] || { echo "ffi-str-borrow-vararg-test: FAIL (fm is not borrowed in the call)" >&2; exit 1; }
# (the temp may hold the call bare or in the variadic cast, ((sp_int)(...)))
case "$line" in
  *'sp_grow(lv_fm)'*'printf(sp_strbuf_read(lv_fm)'*) ;;
  *) echo "ffi-str-borrow-vararg-test: FAIL (grow(fm) is not in a temp ahead of the borrowed read)" >&2; echo "$line" >&2; exit 1 ;;
esac
case "$line" in
  *'printf(sp_strbuf_read(lv_fm)'*'sp_grow('*) echo "ffi-str-borrow-vararg-test: FAIL (grow(fm) is in the call's argument list)" >&2; exit 1 ;;
esac
"$SPINEL" "$tmp/v.rb" -o "$tmp/v" > "$tmp/b.log" 2>&1 ||
  { tail -n 5 "$tmp/b.log" >&2; echo "ffi-str-borrow-vararg-test: FAIL (did not build)" >&2; exit 1; }
out=$("$tmp/v")
[ "$out" = "6:zz" ] || { echo "ffi-str-borrow-vararg-test: FAIL (printed '$out', expected '6:zz')" >&2; exit 1; }

# A borrowed String among the variadic operands is read last too, after an
# operand that grows it (and moves its buffer) has run: beside a borrowed
# format, and beside a literal one.
cat > "$tmp/s.rb" <<'RB'
module LibC
  ffi_func :printf, [:str, :varargs], :int
end
def grow(s)
  s << ("x" * 5000)
  s.bytesize
end
fm = +"%.3s:%d\n"
fm2 = fm
fm2 << ""
s = +"ab"
s2 = s
s2 << ""
LibC.printf(fm, s, grow(s))
t = +"cd"
t2 = t
t2 << ""
LibC.printf("%.3s:%d\n", t, grow(t))
RB
"$SPINEL" "$tmp/s.rb" -o "$tmp/s" > "$tmp/sb.log" 2>&1 ||
  { tail -n 5 "$tmp/sb.log" >&2; echo "ffi-str-borrow-vararg-test: FAIL (the String case did not build)" >&2; exit 1; }
out=$("$tmp/s")
exp=$(printf 'abx:5002\ncdx:5002')
[ "$out" = "$exp" ] || { echo "ffi-str-borrow-vararg-test: FAIL (the String case printed '$out', expected the grown Strings)" >&2; exit 1; }
echo "ffi-str-borrow-vararg-test: pass"
