#!/bin/sh
# A program that does not parse is reported as CRuby with Prism reports it
# (src/parse_errors.c): a `file:line: syntax errors found` line, then each
# error under its source line, with a line-number gutter, two lines of
# context, `>` on the error's line and `^~~` under its location. The same
# message at the same location is shown once (Prism records some twice).
# Color only on a terminal, and not under NO_COLOR or TERM=dumb.
SPINEL=${SPINEL:-bin/spinel}
sp_abs=$(cd "$(dirname "$SPINEL")" && pwd)/$(basename "$SPINEL")
tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-parseerr.XXXXXX") || exit 2
trap 'rm -rf "$tmp"' EXIT
ok=1
fail() { echo "parse-errors-test: FAIL ($1)"; ok=0; }
esc=$(printf '\033')

# one line, the same message twice from Prism: shown once
printf 'x = (1 +\n' > "$tmp/paren.rb"
(cd "$tmp" && TERM=xterm "$sp_abs" paren.rb -S >/dev/null 2>paren.err; test $? -eq 1) || fail "a parse error exits 1"
cat > "$tmp/paren.want" <<'WANT'
paren.rb:1: syntax errors found
> 1 | x = (1 +
    |         ^ expected a matching `)`
    |         ^ unexpected end-of-input, assuming it is closing the parent top level context
    |         ^ unexpected end-of-input; expected an expression after the operator
WANT
cmp -s "$tmp/paren.want" "$tmp/paren.err" || { fail "the block of x = (1 +, its repeated message once"; diff "$tmp/paren.want" "$tmp/paren.err"; }
grep -q "$esc" "$tmp/paren.err" && fail "escape codes on a stderr that is not a terminal"

# several errors: context lines between near ones, a divider over a gap,
# an underline as wide as the location
printf 'def f(a\n  a +\nend\nx = 1\nx = 2\nx = 3\nx = 4\nx = 5\nclass\n  1\nend\n' > "$tmp/multi.rb"
(cd "$tmp" && "$sp_abs" multi.rb -S >/dev/null 2>multi.err)
cat > "$tmp/multi.want" <<'WANT'
multi.rb:2: syntax errors found
   1 | def f(a
>  2 |   a +
     |   ^ unexpected local variable or method; expected a `)` to close the parameters
     |     ^ unexpected 'end', expected a receiver for unary `+`
>  3 | end
     | ^~~ unexpected 'end', assuming it is closing the parent method definition
   4 | x = 1
   5 | x = 2
  ~~~~~~
   8 | x = 5
   9 | class
> 10 |   1
     |   ^ unexpected constant path after `class`; class/module name must be CONSTANT
  11 | end
WANT
cmp -s "$tmp/multi.want" "$tmp/multi.err" || { fail "the blocks of several errors"; diff "$tmp/multi.want" "$tmp/multi.err"; }

# an error in a required file names that file, from the current directory
printf 'def helper(x)\n  x +\nend\n' > "$tmp/pe_lib.rb"
printf 'require_relative "pe_lib"\nputs helper(1)\n' > "$tmp/pe.rb"
(cd "$tmp" && "$sp_abs" pe.rb -S >/dev/null 2>pe.err)
head -1 "$tmp/pe.err" | grep -qx 'pe_lib.rb:3: syntax errors found' || { fail "an error in a required file names that file"; cat "$tmp/pe.err"; }

# on a terminal: colored, unless NO_COLOR or TERM=dumb (util-linux script)
if script -qec true /dev/null >/dev/null 2>&1; then
  tty_err() { (cd "$tmp" && env -u NO_COLOR "$@" script -qec "'$sp_abs' paren.rb -S >/dev/null" /dev/null) 2>&1; }
  tty_err TERM=xterm | grep -q "$esc\\[1;31m^" || fail "no color on a terminal"
  tty_err TERM=xterm NO_COLOR=1 | grep -q "$esc" && fail "escape codes under NO_COLOR"
  tty_err TERM=dumb | grep -q "$esc" && fail "escape codes under TERM=dumb"
fi

if [ $ok -eq 1 ]; then echo "parse-errors-test: pass"; else exit 1; fi
