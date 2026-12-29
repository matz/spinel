#!/bin/sh
# Per-case runner for `make inline-rbs-test` (build/inline-rbs-results/%.res).
# Usage: sh tools/inline_rbs_case.sh <case_name> <result_file>

CASE_NAME="$1"
OUT_FILE="$2"
SPINEL="${SPINEL:-bin/spinel}"
CC="${CC:-cc}"
IRB="${IRB:-test/inline-rbs}"
SP_RT_LIB="${SP_RT_LIB:-lib/libspinel_rt.a}"
RBS_SEED_STRICT="${RBS_SEED_STRICT--Werror=incompatible-pointer-types}"
LDFLAGS="${LDFLAGS:-}"
PLATFORM_LIBS="${PLATFORM_LIBS:-}"
case "$SPINEL" in
  /*|[A-Za-z]:/*) SPINEL_ABS="$SPINEL" ;;
  *)              SPINEL_ABS="$(pwd)/$SPINEL" ;;
esac
TMPBASE="${TMPDIR:-/tmp}"
TMPBASE="${TMPBASE%/}"

irb_ignored() {
  for fl in "" --int-overflow=promote; do
    tools/inline_rbs_ignored.sh "$SPINEL" "$IRB/$1" $fl || ok=0
  done
}

out_dir=$(dirname "$OUT_FILE")
[ -d "$out_dir" ] || mkdir -p "$out_dir" || exit 1
tmp=$(mktemp -d "${TMPBASE}/spinel-inlinerbs.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT
trap 'rm -rf "$tmp"; trap - EXIT; exit 130' INT
trap 'rm -rf "$tmp"; trap - EXIT; exit 143' TERM
ok=1
{ case $CASE_NAME in
false_positives)
"$SPINEL" $IRB/false_positives.rb -c --no-line-map -o "$tmp/a.c" 2>"$tmp/a.err";
"$SPINEL" $IRB/false_positives_plain.rb -c --no-line-map -o "$tmp/b.c" >/dev/null 2>&1;
cmp -s "$tmp/a.c" "$tmp/b.c" || { echo "inline-rbs-test: FAIL (an ordinary comment was read as inline RBS)"; diff "$tmp/b.c" "$tmp/a.c" | head -10; ok=0; };
if grep -vq '^Wrote ' "$tmp/a.err"; then echo "inline-rbs-test: FAIL (an ordinary comment drew a diagnostic)"; sed -n 1,5p "$tmp/a.err"; ok=0; fi;
;;
ignored_symlink)
cp $IRB/warnings_part.rb "$tmp/before.rb";
printf '%s\n' '#!/bin/sh' 'if [ -f "$IRB_SYMLINK_CHECK/before" ]; then stage=after; else stage=before; fi' 'cp part.rb "$IRB_SYMLINK_CHECK/$stage" || exit 1' 'exec "$IRB_SYMLINK_COMPILER" "$@"' > "$tmp/compiler"; chmod +x "$tmp/compiler";
for route in entry required; do
  mkdir "$tmp/$route" "$tmp/$route/check";
  cp "$tmp/before.rb" "$tmp/$route/target.rb";
  mkdir "$tmp/$route/src"; ln -s "$tmp/$route/target.rb" "$tmp/$route/src/part.rb";
  prog="$tmp/$route/src/part.rb";
  if [ $route = required ]; then printf '%s\n' 'require_relative "part"' 'p part_value' > "$tmp/$route/src/main.rb"; prog="$tmp/$route/src/main.rb"; fi;
  IRB_SYMLINK_CHECK="$tmp/$route/check" IRB_SYMLINK_COMPILER="$SPINEL_ABS" tools/inline_rbs_ignored.sh "$tmp/compiler" "$prog" || { echo "inline-rbs-test: FAIL ($route symlink: ignored-annotation check failed)"; ok=0; };
  cmp -s "$tmp/before.rb" "$tmp/$route/target.rb" || { echo "inline-rbs-test: FAIL ($route symlink: the original target changed)"; ok=0; };
  cmp -s "$tmp/before.rb" "$tmp/$route/check/before" && [ -f "$tmp/$route/check/after" ] && ! grep -q '^#:' "$tmp/$route/check/after" || { echo "inline-rbs-test: FAIL ($route symlink: no annotation was removed from the copy)"; ok=0; };
done;
mkdir "$tmp/outside" "$tmp/outside/src"; cp "$tmp/before.rb" "$tmp/outside/target.rb";
printf 'require_relative "%s"\np part_value\n' "$tmp/outside/target.rb" > "$tmp/outside/src/main.rb";
if tools/inline_rbs_ignored.sh "$SPINEL" "$tmp/outside/src/main.rb" > "$tmp/outside/check.log" 2>&1; then echo "inline-rbs-test: FAIL (an absolute required file outside the copy was accepted)"; ok=0; fi;
grep -q 'outside the temporary copy' "$tmp/outside/check.log" && cmp -s "$tmp/before.rb" "$tmp/outside/target.rb" || { echo "inline-rbs-test: FAIL (an absolute required file was not refused unchanged)"; cat "$tmp/outside/check.log"; ok=0; };
;;
ignored_errors)
mkdir "$tmp/src" "$tmp/shims"; cp $IRB/warnings_part.rb "$tmp/src/part.rb";
printf 'p 1\n' > "$tmp/src/plain.rb";
tools/inline_rbs_ignored.sh "$SPINEL" "$tmp/src/plain.rb" || { echo "inline-rbs-test: FAIL (no warnings were treated as an error)"; ok=0; };
for cmd in grep sed awk cat; do
  if [ "$cmd" = awk ]; then
    real=$(command -v awk);
    printf '#!/bin/sh\ncase "$2" in lines=*) exit 2 ;; esac\nexec "%s" "$@"\n' "$real" > "$tmp/shims/$cmd";
  else printf '%s\n' '#!/bin/sh' 'exit 2' > "$tmp/shims/$cmd"; fi;
  chmod +x "$tmp/shims/$cmd"; rc=0;
  PATH="$tmp/shims:$PATH" tools/inline_rbs_ignored.sh "$SPINEL" "$tmp/src/part.rb" || rc=$?;
  [ $rc -eq 2 ] || { echo "inline-rbs-test: FAIL ($cmd failure was not propagated: $rc)"; ok=0; };
  rm "$tmp/shims/$cmd";
done;
;;
warnings)
for fl in "" --int-overflow=promote; do
ovdef=""; [ "$fl" != --int-overflow=promote ] || ovdef=-DSP_INT_OVERFLOW_MODE_PROMOTE;
"$SPINEL" $IRB/warnings.rb $fl -c --no-line-map -o "$tmp/w.c" 2>"$tmp/w.err" || { echo "inline-rbs-test: FAIL (an unapplied annotation stopped the compile)"; sed -n 1,5p "$tmp/w.err"; ok=0; };
"$SPINEL" $IRB/warnings.rb $fl --no-inline-rbs -c --no-line-map -o "$tmp/n.c" >/dev/null 2>&1 || { echo "inline-rbs-test: FAIL (disabled warning fixture did not compile)"; ok=0; };
cmp -s "$tmp/w.c" "$tmp/n.c" || { echo "inline-rbs-test: FAIL (an annotation that was warned about was applied, in part or whole)"; diff "$tmp/n.c" "$tmp/w.c" | head -10; ok=0; };
for ln in 7 12 17 22 28 34 39 45 52 55 56 59 62 64 84 87; do
  grep -q "warnings.rb:$ln:[0-9:]* warning: inline RBS" "$tmp/w.err" || { echo "inline-rbs-test: FAIL (no inline RBS warning at warnings.rb:$ln)"; ok=0; }; done;
grep -q "warnings_part.rb:2:[0-9:]* warning: inline RBS" "$tmp/w.err" || { echo "inline-rbs-test: FAIL (a warning in a required file did not name that file and line)"; ok=0; };
[ "$(grep -c 'warning: inline RBS' "$tmp/w.err")" = 17 ] || { echo "inline-rbs-test: FAIL (expected 17 inline RBS warnings)"; cat "$tmp/w.err"; ok=0; };
if $CC -O0 -Ilib $ovdef "$tmp/w.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/w" 2>/dev/null; then
  "$tmp/w" > "$tmp/w.out" 2>"$tmp/w.run.err"; rc=$?;
  [ $rc -eq 0 ] && [ ! -s "$tmp/w.run.err" ] || { echo "inline-rbs-test: FAIL (warnings.rb $fl: runtime failed)"; ok=0; };
  cmp -s "$tmp/w.out" $IRB/warnings.expected || { echo "inline-rbs-test: FAIL (warnings.rb output differs from CRuby)"; ok=0; };
else echo "inline-rbs-test: FAIL (warnings.rb: C did not compile)"; ok=0; fi;
done;
irb_ignored "warnings.rb";
;;
syntax_error)
if ! "$SPINEL" $IRB/syntax_error.rb -c --no-line-map -o "$tmp/s.c" >"$tmp/s.err" 2>&1; then echo "inline-rbs-test: FAIL (syntax_error.rb did not compile)"; sed -n 1,5p "$tmp/s.err"; ok=0;
else for at in 4:3 7:3 10:21; do
  grep -q "syntax_error.rb:$at: warning: inline RBS: this comment is not applied: it does not parse" "$tmp/s.err" || { echo "inline-rbs-test: FAIL (syntax_error.rb: no warning at $at)"; sed -n 1,9p "$tmp/s.err"; ok=0; }; done;
  [ "$(grep -c 'warning: inline RBS' "$tmp/s.err")" = 3 ] || { echo "inline-rbs-test: FAIL (syntax_error.rb: expected 3 warnings)"; cat "$tmp/s.err"; ok=0; }; fi;
irb_ignored "syntax_error.rb";
;;
syntax_error_rbs)
if "$SPINEL" $IRB/syntax_error_rbs.rb -c --no-line-map -o "$tmp/s.c" >"$tmp/s.err" 2>&1; then echo "inline-rbs-test: FAIL (a malformed # @rbs line compiled)"; ok=0;
else grep -q 'syntax_error_rbs.rb:3:13: inline RBS syntax error' "$tmp/s.err" || { echo "inline-rbs-test: FAIL (a malformed # @rbs line was not reported at its line and column)"; sed -n 1,5p "$tmp/s.err"; ok=0; };
grep -q 'does not start with `@rbs`' "$tmp/s.err" && ! grep -q '`# :`' "$tmp/s.err" || { echo "inline-rbs-test: FAIL (the hint for a malformed # @rbs line is not about # @rbs)"; sed -n 1,5p "$tmp/s.err"; ok=0; }; fi;
;;
syntax_error_multiline)
if ! "$SPINEL" $IRB/syntax_error_multiline.rb -c --no-line-map -o "$tmp/s.c" >"$tmp/s.err" 2>&1; then echo "inline-rbs-test: FAIL (syntax_error_multiline.rb did not compile)"; sed -n 1,5p "$tmp/s.err"; ok=0;
else for at in 4:3; do
  grep -q "syntax_error_multiline.rb:$at: warning: inline RBS: this comment is not applied: it does not parse" "$tmp/s.err" || { echo "inline-rbs-test: FAIL (syntax_error_multiline.rb: no warning at $at)"; sed -n 1,9p "$tmp/s.err"; ok=0; }; done;
  [ "$(grep -c 'warning: inline RBS' "$tmp/s.err")" = 1 ] || { echo "inline-rbs-test: FAIL (syntax_error_multiline.rb: expected 1 warnings)"; cat "$tmp/s.err"; ok=0; }; fi;
irb_ignored "syntax_error_multiline.rb";
;;
two_annotations)
if "$SPINEL" $IRB/two_annotations.rb -c --no-line-map -o "$tmp/t.c" >"$tmp/t.err" 2>&1; then echo "inline-rbs-test: FAIL (two signatures for one method compiled)"; ok=0;
else grep -q 'two_annotations.rb:4:.*two_annotations.rb:3' "$tmp/t.err" || { echo "inline-rbs-test: FAIL (two signatures for one method were refused without naming both)"; sed -n 1,5p "$tmp/t.err"; ok=0; }; fi;
;;
sclass_receiver_def)
"$SPINEL" $IRB/sclass_receiver_def.rb -c --no-line-map -o "$tmp/srd.c" 2>"$tmp/srd.err" || { echo "inline-rbs-test: FAIL (a malformed annotation on a def self. in class << self stopped the build)"; sed -n 1,3p "$tmp/srd.err"; ok=0; };
[ "$(grep -c 'not applied' "$tmp/srd.err")" = 1 ] && grep -q 'sclass_receiver_def.rb:7:' "$tmp/srd.err" || { echo "inline-rbs-test: FAIL (class << self: the def self. annotation was not the one warning, or the receiverless def's was not applied)"; sed -n 1,3p "$tmp/srd.err"; ok=0; };
;;
uncalled_method)
"$SPINEL" $IRB/uncalled_method.rb -c --no-line-map -o "$tmp/u.c" 2>"$tmp/u.err" || { echo "inline-rbs-test: FAIL (an annotated method nothing calls stopped the build)"; sed -n 1,3p "$tmp/u.err"; ok=0; };
if grep -vq '^Wrote ' "$tmp/u.err"; then echo "inline-rbs-test: FAIL (an annotated method nothing calls drew a diagnostic)"; sed -n 1,3p "$tmp/u.err"; ok=0; fi;
if "$SPINEL" $IRB/uncalled_method.rb --rbs $IRB/sig/uncalled_method_disagree -c --no-line-map -o "$tmp/d.c" >"$tmp/d.err" 2>&1; then echo "inline-rbs-test: FAIL (inline RBS on a method nothing calls disagreeing with --rbs compiled)"; ok=0;
else grep -q 'uncalled_method.rb:7:.*names.rbs:2' "$tmp/d.err" || { echo "inline-rbs-test: FAIL (a disagreement on a method nothing calls was refused without naming both)"; sed -n 1,5p "$tmp/d.err"; ok=0; }; fi;
"$SPINEL" $IRB/uncalled_method_replaced.rb --rbs $IRB/sig/uncalled_method_disagree -c --no-line-map -o "$tmp/r.c" 2>"$tmp/r.err" || { echo "inline-rbs-test: FAIL (a replaced annotated method nothing calls stopped the build)"; sed -n 1,3p "$tmp/r.err"; ok=0; };
[ "$(grep -c 'not applied' "$tmp/r.err")" = 1 ] && grep -q 'uncalled_method_replaced.rb:5:3: .*uncalled_method_replaced.rb:8, replaces this one' "$tmp/r.err" || { echo "inline-rbs-test: FAIL (a replaced annotated method nothing calls: the one warning did not name the replacement)"; sed -n 1,3p "$tmp/r.err"; ok=0; };
;;
self_types_agree)
"$SPINEL" $IRB/self_types.rb --rbs $IRB/sig/self_types_agree -c --no-line-map -o "$tmp/both.c" 2>"$tmp/both.err" || { echo "inline-rbs-test: FAIL (an inline -> self agreeing with the class the .rbs names was refused)"; sed -n 1,5p "$tmp/both.err"; ok=0; };
"$SPINEL" $IRB/self_types.rb -c --no-line-map -o "$tmp/inl.c" >/dev/null 2>&1;
cmp -s "$tmp/both.c" "$tmp/inl.c" || { echo "inline-rbs-test: FAIL (-> self and the class the .rbs names compile differently from inline RBS alone)"; ok=0; };
if grep -vq '^Wrote ' "$tmp/both.err"; then echo "inline-rbs-test: FAIL (-> self and the class the .rbs names drew a diagnostic)"; sed -n 1,3p "$tmp/both.err"; ok=0; fi;
;;
precedence_agree)
"$SPINEL" $IRB/precedence.rb --rbs $IRB/sig/precedence_agree -c --no-line-map -o "$tmp/both.c" 2>"$tmp/both.err" || { echo "inline-rbs-test: FAIL (an inline annotation agreeing with --rbs was refused)"; sed -n 1,5p "$tmp/both.err"; ok=0; };
"$SPINEL" $IRB/precedence.rb -c --no-line-map -o "$tmp/inl.c" >/dev/null 2>&1;
cmp -s "$tmp/both.c" "$tmp/inl.c" || { echo "inline-rbs-test: FAIL (agreeing inline RBS and --rbs compile differently from inline RBS alone)"; ok=0; };
if grep -vq '^Wrote ' "$tmp/both.err"; then echo "inline-rbs-test: FAIL (agreeing inline RBS and --rbs drew a diagnostic)"; sed -n 1,3p "$tmp/both.err"; ok=0; fi;
;;
precedence_disagree)
if "$SPINEL" $IRB/precedence.rb --rbs $IRB/sig/precedence_disagree -c --no-line-map -o "$tmp/d.c" >"$tmp/d.err" 2>&1; then echo "inline-rbs-test: FAIL (inline RBS disagreeing with --rbs compiled)"; ok=0;
else grep -q 'precedence.rb:5:.*meter.rbs:2' "$tmp/d.err" || { echo "inline-rbs-test: FAIL (a disagreement with --rbs was refused without naming both)"; sed -n 1,5p "$tmp/d.err"; ok=0; }; fi;
;;
precedence_module_function)
if "$SPINEL" $IRB/precedence_module_function.rb --rbs $IRB/sig/precedence_module_function -c --no-line-map -o "$tmp/d.c" >"$tmp/d.err" 2>&1; then echo "inline-rbs-test: FAIL (inline RBS on a module function disagreeing with --rbs on its includer's copy compiled)"; ok=0;
else grep -q 'precedence_module_function.rb:6:.*disagrees with the .rbs signature at .*gauge.rbs:2' "$tmp/d.err" || { echo "inline-rbs-test: FAIL (a module function's disagreement with --rbs was refused without naming both)"; sed -n 1,5p "$tmp/d.err"; ok=0; }; fi;
;;
reader_pin_precedence)
for fl in "" --int-overflow=promote; do
  ovdef=""; [ "$fl" != --int-overflow=promote ] || ovdef=-DSP_INT_OVERFLOW_MODE_PROMOTE;
  for mode in inline both; do
    rbs=""; [ $mode != both ] || rbs="--rbs $IRB/sig/reader_pin_agree";
    "$SPINEL" $IRB/reader_pin_precedence.rb $fl $rbs -c --no-line-map -o "$tmp/$mode.c" 2>"$tmp/$mode.err" || { echo "inline-rbs-test: FAIL (reader_pin_precedence $mode $fl: the compile failed)"; cat "$tmp/$mode.err"; ok=0; };
    if grep -vq '^Wrote ' "$tmp/$mode.err"; then echo "inline-rbs-test: FAIL (reader_pin_precedence $mode $fl: unexpected diagnostics)"; cat "$tmp/$mode.err"; ok=0; fi;
  done;
  cmp -s "$tmp/inline.c" "$tmp/both.c" || { echo "inline-rbs-test: FAIL (agreeing reader pins changed the C $fl)"; ok=0; };
  if $CC -O0 -Ilib $RBS_SEED_STRICT $ovdef "$tmp/inline.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/x" 2>"$tmp/cc.err"; then
    "$tmp/x" > "$tmp/x.out" 2>"$tmp/x.err"; rc=$?;
    [ $rc -eq 0 ] && [ ! -s "$tmp/x.err" ] && cmp -s "$tmp/x.out" $IRB/reader_pin_precedence.expected || { echo "inline-rbs-test: FAIL (reader_pin_precedence $fl: runtime status, stderr or output differs from CRuby)"; ok=0; };
  else echo "inline-rbs-test: FAIL (reader_pin_precedence $fl: C did not compile)"; sed -n 1,10p "$tmp/cc.err"; ok=0; fi;
  if "$SPINEL" $IRB/reader_pin_precedence.rb $fl --rbs $IRB/sig/reader_pin_disagree -c --no-line-map -o "$tmp/d.c" >"$tmp/d.err" 2>&1; then echo "inline-rbs-test: FAIL (conflicting external reader pins compiled $fl)"; ok=0; fi;
  [ "$(grep -c 'disagrees with the .rbs signature' "$tmp/d.err")" = 4 ] || { echo "inline-rbs-test: FAIL (expected four external reader-pin disagreements $fl)"; cat "$tmp/d.err"; ok=0; };
  for at in 5:2:ExplicitReader 19:6:ImplicitReader 19:7:ImplicitReader 26:11:MemoReader; do
    ln=${at%%:*}; rest=${at#*:}; rln=${rest%%:*}; cn=${rest#*:};
    grep -q "reader_pin_precedence.rb:$ln: inline RBS: the type of $cn @items disagrees with the .rbs signature at .*readers.rbs:$rln$" "$tmp/d.err" || { echo "inline-rbs-test: FAIL (external reader-pin disagreement omitted $at $fl)"; cat "$tmp/d.err"; ok=0; };
  done;
done;
;;
reader_pin_conflicts)
for fl in "" --int-overflow=promote; do
  if "$SPINEL" $IRB/reader_pin_conflicts.rb $fl -c --no-line-map -o "$tmp/d.c" >"$tmp/d.err" 2>&1; then echo "inline-rbs-test: FAIL (conflicting inline reader pins compiled $fl)"; ok=0; fi;
  [ "$(grep -c 'disagrees with another annotation' "$tmp/d.err")" = 4 ] || { echo "inline-rbs-test: FAIL (expected four inline reader-pin disagreements $fl)"; cat "$tmp/d.err"; ok=0; };
  for at in 10:4:IvarFirst 15:18:ReaderFirst 33:30:StringsFirst 45:42:IntegersFirst; do
    ln=${at%%:*}; rest=${at#*:}; prev=${rest%%:*}; cn=${rest#*:};
    grep -q "reader_pin_conflicts.rb:$ln: inline RBS: the type of $cn @items disagrees with another annotation at .*reader_pin_conflicts.rb:$prev$" "$tmp/d.err" || { echo "inline-rbs-test: FAIL (inline reader-pin disagreement omitted $at $fl)"; cat "$tmp/d.err"; ok=0; };
  done;
done;
;;
stray_rb)
"$SPINEL" $IRB/precedence.rb --no-inline-rbs --rbs $IRB/sig/stray -c --no-line-map -o "$tmp/s.c" >/dev/null 2>&1;
"$SPINEL" $IRB/precedence.rb --no-inline-rbs -c --no-line-map -o "$tmp/n.c" >/dev/null 2>&1;
cmp -s "$tmp/s.c" "$tmp/n.c" || { echo "inline-rbs-test: FAIL (a .rb file under an --rbs directory contributed types)"; ok=0; };
;;
override_family)
"$SPINEL" $IRB/override_family.rb -c --no-line-map -o "$tmp/o.c" 2>"$tmp/o.err" || { echo "inline-rbs-test: FAIL (override_family did not compile)"; ok=0; };
grep -q 'override_family.rb:4:[0-9:]* warning: inline RBS' "$tmp/o.err" || { echo "inline-rbs-test: FAIL (an unapplied return on an overridden method was not reported)"; sed -n 1,3p "$tmp/o.err"; ok=0; };
grep -Eq 'sp_RbVal lv_x' "$tmp/o.c" || { echo "inline-rbs-test: FAIL (the parameter of an overridden method lost its annotation)"; ok=0; };
"$SPINEL" $IRB/override_family.rb --no-inline-rbs --rbs $IRB/sig/override_family -c --no-line-map -o "$tmp/r.c" >/dev/null 2>&1;
cmp -s "$tmp/o.c" "$tmp/r.c" || { echo "inline-rbs-test: FAIL (the warned-about return of an overridden method did more than the same .rbs signature does)"; diff "$tmp/r.c" "$tmp/o.c" | head -10; ok=0; };
if $CC -O0 -Ilib "$tmp/o.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/o" 2>/dev/null; then
  "$tmp/o" > "$tmp/o.out" 2>/dev/null; cmp -s "$tmp/o.out" $IRB/override_family.expected || { echo "inline-rbs-test: FAIL (override_family output differs from CRuby)"; ok=0; };
else echo "inline-rbs-test: FAIL (override_family: C did not compile)"; ok=0; fi;
;;
check_false)
for f in check_false check_false_builtin check_false_string_ensure; do
if ! "$SPINEL" $IRB/$f.rb -c --no-line-map -o "$tmp/f.c" 2>/dev/null; then
  echo "inline-rbs-test: FAIL ($f: the compile failed)"; ok=0; continue; fi;
if $CC -O0 -Ilib $RBS_SEED_STRICT -DSP_RBS_CHECK "$tmp/f.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/f" 2>/dev/null; then
  if [ "$f" = check_false_string_ensure ]; then
    "$tmp/f" valid > "$tmp/f.valid" 2>&1 && printf '%s\n' '"honest"' nil true | cmp -s - "$tmp/f.valid" || { echo "inline-rbs-test: FAIL ($f: valid String and nil returns differ)"; cat "$tmp/f.valid"; ok=0; };
  fi;
  if "$tmp/f" > "$tmp/f.out" 2>&1; then echo "inline-rbs-test: FAIL ($f: a false inline annotation did NOT abort under -DSP_RBS_CHECK)"; ok=0;
  else diagnostic='seed violated';
    if [ "$f" = check_false_string_ensure ]; then diagnostic='seed violated: the return value'; fi;
    grep -Fq "$diagnostic" "$tmp/f.out" || { echo "inline-rbs-test: FAIL ($f: a false inline annotation aborted without naming the slot)"; sed -n 1,3p "$tmp/f.out"; ok=0; }; fi;
else echo "inline-rbs-test: FAIL ($f: C did not compile)"; ok=0; fi;
done;
for h in check_honest builtin_classes; do
if ! "$SPINEL" $IRB/$h.rb -c --no-line-map -o "$tmp/h.c" 2>/dev/null; then
  echo "inline-rbs-test: FAIL ($h: the compile failed)"; ok=0; continue; fi;
if $CC -O0 -Ilib $RBS_SEED_STRICT -DSP_RBS_CHECK "$tmp/h.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/h" 2>/dev/null; then
  "$tmp/h" > "$tmp/h.out" 2>&1; cmp -s "$tmp/h.out" $IRB/$h.expected || { echo "inline-rbs-test: FAIL ($h: the run-time check fired on an honest inline annotation)"; ok=0; };
else echo "inline-rbs-test: FAIL ($h: C did not compile under -DSP_RBS_CHECK)"; ok=0; fi;
done;
;;
off_switch)
for t in warnings syntax_error; do
  "$SPINEL" $IRB/$t.rb --no-inline-rbs -c --no-line-map -o "$tmp/n.c" 2>"$tmp/n.err" || { echo "inline-rbs-test: FAIL ($t: disabled annotations stopped the compile)"; ok=0; };
  if grep -vq '^Wrote ' "$tmp/n.err"; then echo "inline-rbs-test: FAIL ($t: disabled annotations produced diagnostics)"; ok=0; fi;
done;
;;
placements)
for fl in "" --int-overflow=promote; do
  ovdef=""; [ "$fl" != --int-overflow=promote ] || ovdef=-DSP_INT_OVERFLOW_MODE_PROMOTE;
  "$SPINEL" $IRB/placements.rb $fl -c --no-line-map -o "$tmp/i.c" 2>"$tmp/i.err" || { echo "inline-rbs-test: FAIL (placements: an unused annotation stopped the compile)"; cat "$tmp/i.err"; ok=0; };
  "$SPINEL" $IRB/placements.rb $fl --no-inline-rbs -c --no-line-map -o "$tmp/n.c" >/dev/null 2>&1 || { echo "inline-rbs-test: FAIL (placements: disabled compile failed)"; ok=0; };
  cmp -s "$tmp/i.c" "$tmp/n.c" || { echo "inline-rbs-test: FAIL (placements: an unused annotation produced type facts)"; diff "$tmp/n.c" "$tmp/i.c" | head -10; ok=0; };
  for ln in 6 12 16 19 22 30 35 38 45 50 55 60 65 71 77; do
    grep -q "placements.rb:$ln:[0-9:]* warning: inline RBS" "$tmp/i.err" || { echo "inline-rbs-test: FAIL (placements: no unused-annotation warning at line $ln)"; ok=0; };
  done;
  [ "$(grep -c 'warning: inline RBS' "$tmp/i.err")" = 15 ] || { echo "inline-rbs-test: FAIL (placements: expected fifteen unused-annotation warnings)"; cat "$tmp/i.err"; ok=0; };
  if grep -Evq '^Wrote |warning: inline RBS' "$tmp/i.err"; then echo "inline-rbs-test: FAIL (placements: unexpected diagnostics)"; cat "$tmp/i.err"; ok=0; fi;
  if $CC -O0 -Ilib $RBS_SEED_STRICT $ovdef "$tmp/i.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/x" 2>"$tmp/cc.err"; then
    "$tmp/x" > "$tmp/x.out" 2>"$tmp/x.err"; rc=$?;
    [ $rc -eq 0 ] && [ ! -s "$tmp/x.err" ] && cmp -s "$tmp/x.out" $IRB/placements.expected || { echo "inline-rbs-test: FAIL (placements: runtime differs from CRuby)"; ok=0; };
  else echo "inline-rbs-test: FAIL (placements: C did not compile)"; sed -n 1,10p "$tmp/cc.err"; ok=0; fi;
done;
irb_ignored "placements.rb";
;;
duplicate_reopen_agree)
"$SPINEL" $IRB/$CASE_NAME.rb -c --no-line-map -o "$tmp/i.c" 2>"$tmp/i.err" || { echo "inline-rbs-test: FAIL ($CASE_NAME: the inline compile failed)"; cat "$tmp/i.err"; ok=0; };
if grep -vq '^Wrote ' "$tmp/i.err"; then echo "inline-rbs-test: FAIL (agreeing reopened definitions produced diagnostics)"; cat "$tmp/i.err"; ok=0; fi;
grep -q 'sp_RbVal sp_K_m(sp_K \*self, sp_RbVal lv_x)' "$tmp/i.c" || { echo "inline-rbs-test: FAIL (the final agreeing definition lost its annotation)"; ok=0; };
"$SPINEL" $IRB/$CASE_NAME.rb --no-inline-rbs -c --no-line-map -o "$tmp/n.c" >/dev/null 2>&1;
if cmp -s "$tmp/i.c" "$tmp/n.c"; then echo "inline-rbs-test: FAIL (agreeing reopened annotations changed nothing)"; ok=0; fi;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/i.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/x" 2>"$tmp/cc.err"; then
  "$tmp/x" > "$tmp/x.out" 2>"$tmp/x.err"; rc=$?;
  [ $rc -eq 0 ] && [ ! -s "$tmp/x.err" ] && cmp -s "$tmp/x.out" $IRB/$CASE_NAME.expected || { echo "inline-rbs-test: FAIL (agreeing reopened definitions differ from CRuby)"; ok=0; };
else echo "inline-rbs-test: FAIL ($CASE_NAME: C did not compile)"; sed -n 1,10p "$tmp/cc.err"; ok=0; fi;
;;
duplicate_reopen_disagree|duplicate_nilable)
case $CASE_NAME in duplicate_reopen_disagree) lines="9 4" ;; duplicate_nilable) lines="10 5" ;; esac;
if "$SPINEL" $IRB/$CASE_NAME.rb -c --no-line-map -o "$tmp/d.c" >"$tmp/d.err" 2>&1; then echo "inline-rbs-test: FAIL ($CASE_NAME: two different signatures for one method compiled)"; ok=0;
else for ln in $lines; do grep -q "$CASE_NAME.rb:$ln" "$tmp/d.err" || { echo "inline-rbs-test: FAIL ($CASE_NAME: the refusal does not name line $ln)"; sed -n 1,5p "$tmp/d.err"; ok=0; }; done; fi;
;;
precedence_objarray)
if "$SPINEL" $IRB/precedence_objarray.rb --rbs $IRB/sig/precedence_disagree_objarray -c --no-line-map -o "$tmp/d.c" >"$tmp/d.err" 2>&1; then echo "inline-rbs-test: FAIL (Array[Foo] inline and Array[Bar] in --rbs compiled)"; ok=0;
else grep -q 'precedence_objarray.rb:7:.*box.rbs:2' "$tmp/d.err" || { echo "inline-rbs-test: FAIL (an array-of-class disagreement with --rbs was refused without naming both)"; sed -n 1,5p "$tmp/d.err"; ok=0; }; fi;
"$SPINEL" $IRB/precedence_objarray.rb --rbs $IRB/sig/precedence_agree_objarray -c --no-line-map -o "$tmp/both.c" 2>"$tmp/both.err" || { echo "inline-rbs-test: FAIL (Array[Foo] inline and in --rbs was refused)"; sed -n 1,5p "$tmp/both.err"; ok=0; };
"$SPINEL" $IRB/precedence_objarray.rb -c --no-line-map -o "$tmp/inl.c" 2>"$tmp/inl.err";
cmp -s "$tmp/both.c" "$tmp/inl.c" || { echo "inline-rbs-test: FAIL (agreeing Array[Foo] inline and in --rbs compile differently from inline alone)"; ok=0; };
grep -v '^Wrote ' "$tmp/both.err" > "$tmp/both.e"; grep -v '^Wrote ' "$tmp/inl.err" > "$tmp/inl.e";
cmp -s "$tmp/both.e" "$tmp/inl.e" || { echo "inline-rbs-test: FAIL (agreeing Array[Foo] inline and in --rbs drew a diagnostic inline alone does not)"; diff "$tmp/inl.e" "$tmp/both.e" | head -5; ok=0; };
;;
duplicate_rbs_decl)
for mode in "" --no-inline-rbs; do
  if "$SPINEL" $IRB/duplicate_rbs_decl.rb $mode --rbs $IRB/sig/duplicate_rbs_decl -c --no-line-map -o "$tmp/d.c" >"$tmp/d.err" 2>&1; then echo "inline-rbs-test: FAIL (two different .rbs declarations of one method compiled${mode:+ with $mode})"; ok=0;
  else grep -q 'declares Router#path twice with different signatures' "$tmp/d.err" || { echo "inline-rbs-test: FAIL (an inline annotation changed how --rbs refuses two declarations of one method${mode:+ with $mode})"; sed -n 1,5p "$tmp/d.err"; ok=0; }; fi;
done;
;;
redefine_unannotated|redefine_unannotated_req|redefine_define_method|redefine_class_eval|redefine_ignored)
case $CASE_NAME in redefine_unannotated) at=7; other="redefine_unannotated.rb:12" ;; redefine_unannotated_req) at=4; other="redefine_unannotated_part.rb:2" ;;
  redefine_define_method) at=5; other="redefine_define_method.rb:7" ;; redefine_class_eval) at=4; other="redefine_class_eval.rb:9" ;;
  redefine_ignored) at=6; other="redefine_ignored.rb:12" ;; esac;
"$SPINEL" $IRB/$CASE_NAME.rb -c --no-line-map -o "$tmp/i.c" 2>"$tmp/i.err" || { echo "inline-rbs-test: FAIL ($CASE_NAME: an annotation on a replaced definition stopped the compile)"; sed -n 1,5p "$tmp/i.err"; ok=0; };
grep -q "$CASE_NAME.rb:$at:[0-9:]* warning: inline RBS: .* without an applied annotation, at [^ ]*$other, replaces this one" "$tmp/i.err" || { echo "inline-rbs-test: FAIL ($CASE_NAME: no warning at line $at naming the definition at $other that replaces it)"; sed -n 1,5p "$tmp/i.err"; ok=0; };
irb_ignored "$CASE_NAME.rb";
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/i.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/x" 2>/dev/null; then
  "$tmp/x" > "$tmp/x.out" 2>"$tmp/x.err"; rc=$?; [ $rc -eq 0 ] || { echo "inline-rbs-test: FAIL ($CASE_NAME exited $rc; CRuby exits 0)"; ok=0; };
  cmp -s "$tmp/x.out" $IRB/$CASE_NAME.expected || { echo "inline-rbs-test: FAIL ($CASE_NAME output differs from CRuby)"; ok=0; };
else echo "inline-rbs-test: FAIL ($CASE_NAME: C did not compile)"; ok=0; fi;
;;
redefine_refused)
for mode in "" "--rbs $IRB/sig/redefine_refused"; do
  "$SPINEL" $IRB/redefine_refused.rb $mode -c --no-line-map -o "$tmp/i.c" 2>"$tmp/i.err" || { echo "inline-rbs-test: FAIL (redefine_refused $mode: a replaced annotation and a refused one stopped the compile)"; sed -n 1,5p "$tmp/i.err"; ok=0; continue; };
  grep -q "redefine_refused.rb:7:[0-9:]* warning: inline RBS: .* without an applied annotation, at [^ ]*redefine_refused.rb:10, replaces this one" "$tmp/i.err" || { echo "inline-rbs-test: FAIL (redefine_refused $mode: no warning at line 7 naming the definition at line 10 that replaces it)"; sed -n 1,5p "$tmp/i.err"; ok=0; };
  grep -q 'redefine_refused.rb:9:3: warning: inline RBS: the signature of `m` is not applied: `Wibble` names no type Spinel can pin' "$tmp/i.err" || { echo "inline-rbs-test: FAIL (redefine_refused $mode: the refused annotation at line 9 was not reported as written)"; sed -n 1,5p "$tmp/i.err"; ok=0; };
  "$SPINEL" $IRB/redefine_refused.rb $mode --no-inline-rbs -c --no-line-map -o "$tmp/n.c" >/dev/null 2>&1;
  cmp -s "$tmp/i.c" "$tmp/n.c" || { echo "inline-rbs-test: FAIL (redefine_refused $mode: an annotation that was reported was applied, in part or whole)"; diff "$tmp/n.c" "$tmp/i.c" | head -10; ok=0; };
  if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/i.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/x" 2>/dev/null; then
    "$tmp/x" > "$tmp/x.out" 2>"$tmp/x.err"; rc=$?; [ $rc -eq 0 ] || { echo "inline-rbs-test: FAIL (redefine_refused $mode exited $rc; CRuby exits 0)"; ok=0; };
    cmp -s "$tmp/x.out" $IRB/redefine_refused.expected || { echo "inline-rbs-test: FAIL (redefine_refused $mode output differs from CRuby)"; ok=0; };
  else echo "inline-rbs-test: FAIL (redefine_refused $mode: C did not compile)"; ok=0; fi;
done;
irb_ignored "redefine_refused.rb";
for fl in "" --int-overflow=promote; do tools/inline_rbs_ignored.sh "$SPINEL" $IRB/redefine_refused.rb --rbs sig/redefine_refused $fl || ok=0; done;
;;
mixin_contradicted)
"$SPINEL" $IRB/mixin_truthful.rb -c --no-line-map -o "$tmp/t.c" 2>"$tmp/t.err" || { echo "inline-rbs-test: FAIL (mixin_truthful: a true annotation on a mixed-in module's method stopped the compile)"; sed -n 1,5p "$tmp/t.err"; ok=0; };
if grep -vq '^Wrote ' "$tmp/t.err"; then echo "inline-rbs-test: FAIL (mixin_truthful: the compile printed a diagnostic)"; sed -n 1,5p "$tmp/t.err"; ok=0; fi;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/t.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/x" 2>/dev/null; then
  "$tmp/x" > "$tmp/x.out" 2>"$tmp/x.err"; rc=$?; [ $rc -eq 0 ] || { echo "inline-rbs-test: FAIL (mixin_truthful exited $rc; CRuby exits 0)"; ok=0; };
  cmp -s "$tmp/x.out" $IRB/mixin_truthful.expected || { echo "inline-rbs-test: FAIL (mixin_truthful output differs from CRuby)"; ok=0; };
else echo "inline-rbs-test: FAIL (mixin_truthful: C did not compile)"; ok=0; fi;
for g in mixin_class_first mixin_module_first; do
  "$SPINEL" $IRB/mixin_per_class.rb --rbs $IRB/sig/$g -c --no-line-map -o "$tmp/o.c" 2>"$tmp/o.err" || { echo "inline-rbs-test: FAIL ($g: a class's --rbs signature beside the module's stopped the compile)"; sed -n 1,5p "$tmp/o.err"; ok=0; };
  grep -q 'float sp_Left_id(sp_Left \*self, sp_o*float lv_x)' "$tmp/o.c" && grep -q 'sp_String \* sp_Right_id(sp_Right \*self, sp_String \* lv_x)' "$tmp/o.c" || { echo "inline-rbs-test: FAIL ($g: the class's own signature did not stay on its copy beside the module's)"; ok=0; };
done;
for g in mixin_reader_module_first mixin_reader_class_first; do
  if "$SPINEL" $IRB/mixin_reader_ivar.rb --rbs $IRB/sig/$g -c --no-line-map -o "$tmp/v.c" >"$tmp/v.err" 2>&1; then echo "inline-rbs-test: FAIL ($g: a module reader's --rbs return that disagrees with the class's ivar declaration compiled)"; ok=0; fi;
  grep -q "contradicted: the return declaration of C#items disagrees with the declared type of C @items" "$tmp/v.err" || { echo "inline-rbs-test: FAIL ($g: the reader's return was not checked against the class's ivar declaration)"; sed -n 1,5p "$tmp/v.err"; ok=0; };
done;
for g in "mixin_reader_extend.rb --rbs $IRB/sig/mixin_reader_extend" "mixin_reader_extend_inline.rb --rbs $IRB/sig/mixin_reader_extend_inline" "mixin_reader_extend_inline_late.rb --rbs $IRB/sig/mixin_reader_extend_inline" mixin_reader_extend_inline_reader.rb reader_sides_class_first.rb reader_sides_instance_first.rb "strict_setter_instance_side.rb --strict-rbs"; do
  b=${g%%.rb*};
  "$SPINEL" $IRB/$g -c --no-line-map -o "$tmp/w.c" >"$tmp/w.err" 2>&1 || { echo "inline-rbs-test: FAIL ($b: a class object's and an instance's variable of one name with two types were refused)"; sed -n 1,5p "$tmp/w.err"; ok=0; continue; };
  if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/w.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/wz" 2>/dev/null; then
    "$tmp/wz" > "$tmp/wz.out" 2>"$tmp/wz.err"; rc=$?; [ $rc -eq 0 ] || { echo "inline-rbs-test: FAIL ($b exited $rc; CRuby exits 0)"; ok=0; };
    cmp -s "$tmp/wz.out" $IRB/$b.expected || { echo "inline-rbs-test: FAIL ($b output differs from CRuby)"; ok=0; };
  else echo "inline-rbs-test: FAIL ($b: C did not compile)"; ok=0; fi;
done;
"$SPINEL" $IRB/mixin_reader_extend_and_include.rb -c --no-line-map -o "$tmp/w.c" >"$tmp/w.err" 2>&1 || { echo "inline-rbs-test: FAIL (mixin_reader_extend_and_include: readers mixed in on the two sides with two return types were refused)"; sed -n 1,5p "$tmp/w.err"; ok=0; };
[ "$(grep -c "warning: inline RBS: the signature of .items. is not applied to its copy in C" "$tmp/w.err")" = 2 ] || { echo "inline-rbs-test: FAIL (mixin_reader_extend_and_include: expected a warning for each of the two signatures)"; sed -n 1,5p "$tmp/w.err"; ok=0; };
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/w.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/wy" 2>/dev/null; then
  "$tmp/wy" > "$tmp/wy.out" 2>"$tmp/wy.err"; rc=$?; [ $rc -eq 0 ] || { echo "inline-rbs-test: FAIL (mixin_reader_extend_and_include exited $rc; CRuby exits 0)"; ok=0; };
  cmp -s "$tmp/wy.out" $IRB/mixin_reader_extend_and_include.expected || { echo "inline-rbs-test: FAIL (mixin_reader_extend_and_include output differs from CRuby)"; ok=0; };
else echo "inline-rbs-test: FAIL (mixin_reader_extend_and_include: C did not compile)"; ok=0; fi;
"$SPINEL" $IRB/mixin_reader_sides_mixed.rb --rbs $IRB/sig/mixin_reader_sides_mixed -c --no-line-map -o "$tmp/w.c" >"$tmp/w.err" 2>&1 || { echo "inline-rbs-test: FAIL (mixin_reader_sides_mixed: an inline reader signature beside a --rbs one on the other side was refused)"; sed -n 1,5p "$tmp/w.err"; ok=0; };
[ "$(grep -c "warning: .*the signature of .items. is not applied to its copy in C" "$tmp/w.err")" = 2 ] || { echo "inline-rbs-test: FAIL (mixin_reader_sides_mixed: expected a warning for each of the two signatures)"; sed -n 1,5p "$tmp/w.err"; ok=0; };
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/w.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/wm" 2>/dev/null; then
  "$tmp/wm" > "$tmp/wm.out" 2>"$tmp/wm.err"; rc=$?; [ $rc -eq 0 ] || { echo "inline-rbs-test: FAIL (mixin_reader_sides_mixed exited $rc; CRuby exits 0)"; ok=0; };
  cmp -s "$tmp/wm.out" $IRB/mixin_reader_sides_mixed.expected || { echo "inline-rbs-test: FAIL (mixin_reader_sides_mixed output differs from CRuby)"; ok=0; };
else echo "inline-rbs-test: FAIL (mixin_reader_sides_mixed: C did not compile)"; ok=0; fi;
"$SPINEL" $IRB/mixin_reader_sides_unapplied.rb -c --no-line-map -o "$tmp/w.c" >"$tmp/w.err" 2>&1 || { echo "inline-rbs-test: FAIL (mixin_reader_sides_unapplied did not compile)"; sed -n 1,5p "$tmp/w.err"; ok=0; };
if grep -q "is not applied to its copy in C" "$tmp/w.err"; then echo "inline-rbs-test: FAIL (mixin_reader_sides_unapplied: an inline signature that is not applied was held against the other side)"; sed -n 1,5p "$tmp/w.err"; ok=0; fi;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/w.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/wu" 2>/dev/null; then
  "$tmp/wu" > "$tmp/wu.out" 2>"$tmp/wu.err"; rc=$?; [ $rc -eq 0 ] || { echo "inline-rbs-test: FAIL (mixin_reader_sides_unapplied exited $rc; CRuby exits 0)"; ok=0; };
  cmp -s "$tmp/wu.out" $IRB/mixin_reader_sides_unapplied.expected || { echo "inline-rbs-test: FAIL (mixin_reader_sides_unapplied output differs from CRuby)"; ok=0; };
else echo "inline-rbs-test: FAIL (mixin_reader_sides_unapplied: C did not compile)"; ok=0; fi;
"$SPINEL" $IRB/mixin_reader_copy_specific.rb --rbs $IRB/sig/mixin_reader_copy_specific -c --no-line-map -o "$tmp/w.c" >"$tmp/w.err" 2>&1 || { echo "inline-rbs-test: FAIL (mixin_reader_copy_specific did not compile)"; sed -n 1,5p "$tmp/w.err"; ok=0; };
if grep -q "is not applied to its copy in C" "$tmp/w.err"; then echo "inline-rbs-test: FAIL (mixin_reader_copy_specific: copy-specific signature on D caused clash warning on C)"; sed -n 1,5p "$tmp/w.err"; ok=0; fi;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/w.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/wc" 2>/dev/null; then
  "$tmp/wc" > "$tmp/wc.out" 2>"$tmp/wc.err"; rc=$?; [ $rc -eq 0 ] || { echo "inline-rbs-test: FAIL (mixin_reader_copy_specific exited $rc; CRuby exits 0)"; ok=0; };
  cmp -s "$tmp/wc.out" $IRB/mixin_reader_copy_specific.expected || { echo "inline-rbs-test: FAIL (mixin_reader_copy_specific output differs from CRuby)"; ok=0; };
else echo "inline-rbs-test: FAIL (mixin_reader_copy_specific: C did not compile)"; ok=0; fi;
if "$SPINEL" --strict-rbs $IRB/mixin_reader_copy_specific_bad.rb --rbs $IRB/sig/mixin_reader_copy_specific -c --no-line-map -o "$tmp/wb.c" >"$tmp/wb.err" 2>&1; then
  echo "inline-rbs-test: FAIL (mixin_reader_copy_specific_bad: IntShelf pin was dropped for C#items)"; ok=0;
elif ! grep -q "parameter n of items is declared Integer" "$tmp/wb.err"; then
  echo "inline-rbs-test: FAIL (mixin_reader_copy_specific_bad: unexpected strict-rbs error)"; sed -n 1,5p "$tmp/wb.err"; ok=0;
fi;
"$SPINEL" $IRB/reader_sides_agree.rb --strict-rbs -c --no-line-map -o "$tmp/w.c" >"$tmp/w.err" 2>&1 || { echo "inline-rbs-test: FAIL (reader_sides_agree: a class-method reader and an instance reader of one type were refused)"; sed -n 1,5p "$tmp/w.err"; ok=0; };
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/w.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/wx" 2>/dev/null; then
  "$tmp/wx" > "$tmp/wx.out" 2>"$tmp/wx.err"; rc=$?; [ $rc -eq 0 ] || { echo "inline-rbs-test: FAIL (reader_sides_agree exited $rc; CRuby exits 0)"; ok=0; };
  cmp -s "$tmp/wx.out" $IRB/reader_sides_agree.expected || { echo "inline-rbs-test: FAIL (reader_sides_agree output differs from CRuby)"; ok=0; };
else echo "inline-rbs-test: FAIL (reader_sides_agree: C did not compile)"; ok=0; fi;
if "$SPINEL" $IRB/strict_setter_class_side.rb --strict-rbs -c --no-line-map -o "$tmp/w.c" >"$tmp/w.err" 2>&1; then echo "inline-rbs-test: FAIL (strict_setter_class_side compiled)"; ok=0; fi;
grep -q -e 'strict_setter_class_side.rb:9: --strict-rbs:.*@items is declared Array\[String\] at .*strict_setter_class_side.rb:5 but this assigns Array\[Integer\]' "$tmp/w.err" || { echo "inline-rbs-test: FAIL (strict_setter_class_side: the class object's writer was not checked against its declaration)"; sed -n 1,5p "$tmp/w.err"; ok=0; };
for g in mixin_hint_module_first mixin_hint_class_first; do
  "$SPINEL" $IRB/mixin_class_hint.rb --rbs $IRB/sig/$g -c --no-line-map -o "$tmp/h.c" 2>"$tmp/h.err" || { echo "inline-rbs-test: FAIL ($g: a class's --rbs signature beside the module's stopped the compile)"; sed -n 1,5p "$tmp/h.err"; ok=0; };
  if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/h.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/hx" 2>/dev/null; then
    "$tmp/hx" > "$tmp/hx.out" 2>"$tmp/hx.err"; rc=$?; [ $rc -eq 0 ] || { echo "inline-rbs-test: FAIL ($g: mixin_class_hint exited $rc; CRuby exits 0)"; ok=0; };
    cmp -s "$tmp/hx.out" $IRB/mixin_class_hint.expected || { echo "inline-rbs-test: FAIL ($g: mixin_class_hint output differs from CRuby)"; ok=0; };
  else echo "inline-rbs-test: FAIL ($g: mixin_class_hint: C did not compile)"; ok=0; fi;
done;
"$SPINEL" $IRB/mixin_per_class.rb --rbs $IRB/sig/mixin_per_class -c --no-line-map -o "$tmp/p.c" 2>"$tmp/p.err" || { echo "inline-rbs-test: FAIL (mixin_per_class: a --rbs signature for each including class stopped the compile)"; sed -n 1,5p "$tmp/p.err"; ok=0; };
if grep -vq '^Wrote ' "$tmp/p.err"; then echo "inline-rbs-test: FAIL (mixin_per_class: the compile printed a diagnostic)"; sed -n 1,5p "$tmp/p.err"; ok=0; fi;
grep -q 'float sp_Left_id(sp_Left \*self, sp_o*float lv_x)' "$tmp/p.c" && grep -q 'sp_String \* sp_Right_id(sp_Right \*self, sp_String \* lv_x)' "$tmp/p.c" || { echo "inline-rbs-test: FAIL (mixin_per_class: a class's signature did not stay on its own copy)"; grep '_id(.*;' "$tmp/p.c" | head -4; ok=0; };
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/p.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/px" 2>/dev/null; then
  "$tmp/px" > "$tmp/px.out" 2>"$tmp/px.err"; rc=$?; [ $rc -eq 0 ] || { echo "inline-rbs-test: FAIL (mixin_per_class exited $rc; CRuby exits 0)"; ok=0; };
  cmp -s "$tmp/px.out" $IRB/mixin_per_class.expected || { echo "inline-rbs-test: FAIL (mixin_per_class output differs from CRuby)"; ok=0; };
else echo "inline-rbs-test: FAIL (mixin_per_class: C did not compile)"; ok=0; fi;
for tp in mixin_include=14:twice mixin_extend=13:twice mixin_prepend=14:t mixin_req=10:twice; do
  t=${tp%%=*}; pos=${tp#*=};
  if "$SPINEL" $IRB/$t.rb -c --no-line-map -o "$tmp/i.c" >"$tmp/i.err" 2>&1; then echo "inline-rbs-test: FAIL ($t: a false annotation on a mixed-in module's method compiled)"; ok=0; fi;
  grep -q "$t.rb:${pos%%:*}: .*contradicted: parameter n of ${pos##*:} " "$tmp/i.err" || { echo "inline-rbs-test: FAIL ($t: the annotation on ${pos##*:} was not applied and refused at line ${pos%%:*})"; sed -n 1,5p "$tmp/i.err"; ok=0; };
  if grep -q 'warning: inline RBS' "$tmp/i.err"; then echo "inline-rbs-test: FAIL ($t: an annotation that applies was reported as not applied)"; grep 'warning: inline RBS' "$tmp/i.err"; ok=0; fi;
done;
if "$SPINEL" $IRB/mixin_include.rb --no-inline-rbs --rbs $IRB/sig/mixin_include -c --no-line-map -o "$tmp/r.c" >"$tmp/r.err" 2>&1; then echo "inline-rbs-test: FAIL (mixin_include: a false --rbs signature on a mixed-in module's method compiled)"; ok=0; fi;
grep -q "mixin_include.rb:14: .*contradicted: parameter n of twice " "$tmp/r.err" || { echo "inline-rbs-test: FAIL (mixin_include: the --rbs signature on twice was not applied and refused at line 14)"; sed -n 1,5p "$tmp/r.err"; ok=0; };
if "$SPINEL" $IRB/mixin_controls.rb -c --no-line-map -o "$tmp/c.c" >"$tmp/c.err" 2>&1; then echo "inline-rbs-test: FAIL (mixin_controls: false annotations on methods no mixin copies compiled)"; ok=0; fi;
for ln in 35:wide 45:sup 46:cls 47:copy 48:own 49:peek 51:mine 52:solo; do
  grep -q "mixin_controls.rb:${ln%%:*}: .*contradicted: parameter n of ${ln##*:} " "$tmp/c.err" || { echo "inline-rbs-test: FAIL (mixin_controls: the annotation on ${ln##*:} was not applied and refused at line ${ln%%:*})"; ok=0; }; done;
if grep -q 'warning: inline RBS' "$tmp/c.err"; then echo "inline-rbs-test: FAIL (mixin_controls: an annotation that applies was reported as not applied)"; grep 'warning: inline RBS' "$tmp/c.err"; ok=0; fi;
if "$SPINEL" $IRB/mixin_ivar.rb -c --no-line-map -o "$tmp/v.c" >"$tmp/v.err" 2>&1; then echo "inline-rbs-test: FAIL (mixin_ivar: a false instance variable annotation compiled)"; ok=0; fi;
[ "$(grep -c 'mixin_ivar.rb:9: inline RBS annotation contradicted: @x' "$tmp/v.err")" = 1 ] || { echo "inline-rbs-test: FAIL (mixin_ivar: one false assignment was not reported exactly once)"; cat "$tmp/v.err"; ok=0; };
;;
analyzer_warnings)
"$SPINEL" $IRB/analyzer_warnings.rb -c --no-line-map -o "$tmp/w.c" 2>"$tmp/w.err" || { echo "inline-rbs-test: FAIL (an annotation the compiler cannot apply stopped the compile)"; sed -n 1,5p "$tmp/w.err"; ok=0; };
"$SPINEL" $IRB/analyzer_warnings.rb --no-inline-rbs -c --no-line-map -o "$tmp/n.c" >/dev/null 2>&1;
cmp -s "$tmp/w.c" "$tmp/n.c" || { echo "inline-rbs-test: FAIL (an annotation the compiler reported was applied, in part or whole)"; diff "$tmp/n.c" "$tmp/w.c" | head -10; ok=0; };
irb_ignored "analyzer_warnings.rb";
for w in 'analyzer_warnings_part.rb:3:3: warning: inline RBS: the signature of `part_count` is not applied: `Array[Set]` names no type' \
         'analyzer_warnings.rb:9:3: warning: inline RBS: the declaration of @log is not applied: `Array[UnknownTime]` names no type' \
         'analyzer_warnings.rb:12:24: warning: inline RBS: this type is not applied: `Regexp?` names no type' \
         'analyzer_warnings.rb:10:3: warning: inline RBS: the declaration of @zone is not applied: `Net::HTTP` names no type' \
         'analyzer_warnings.rb:20:3: warning: inline RBS: the signature of `at` is not applied: `Regexp` names no type' \
         'analyzer_warnings.rb:25:3: warning: inline RBS: the signature of `size` is not applied: `Pathname` names no type' \
         'analyzer_warnings.rb:33:1: warning: inline RBS: this instance variable declaration is not applied: it is not inside a class body'; do
  grep -qF "$w" "$tmp/w.err" || { echo "inline-rbs-test: FAIL (no warning '$w')"; ok=0; }; done;
[ "$(grep -c 'warning: inline RBS' "$tmp/w.err")" = 7 ] || { echo "inline-rbs-test: FAIL (expected 7 inline RBS warnings)"; cat "$tmp/w.err"; ok=0; };
if grep -q 'obj_' "$tmp/w.err"; then echo "inline-rbs-test: FAIL (a warning spelled a type as a seed tag, not as written)"; ok=0; fi;
if $CC -O0 -Ilib "$tmp/w.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/w" 2>/dev/null; then
  "$tmp/w" > "$tmp/w.out" 2>/dev/null; cmp -s "$tmp/w.out" $IRB/analyzer_warnings.expected || { echo "inline-rbs-test: FAIL (analyzer_warnings.rb output differs from CRuby)"; ok=0; };
else echo "inline-rbs-test: FAIL (analyzer_warnings.rb: C did not compile)"; ok=0; fi;
;;
desugared_warnings)
"$SPINEL" $IRB/desugared_warnings.rb -c --no-line-map -o "$tmp/w.c" 2>"$tmp/w.err" || { echo "inline-rbs-test: FAIL (desugared_warnings: the compile failed)"; sed -n 1,5p "$tmp/w.err"; ok=0; };
irb_ignored "desugared_warnings.rb";
for w in 'desugared_warnings.rb:11:3: warning: inline RBS: the signature of `compact_blank` is not applied: `Array[T]` names no type'; do
  grep -qF "$w" "$tmp/w.err" || { echo "inline-rbs-test: FAIL (no warning '$w')"; ok=0; }; done;
[ "$(grep -c 'warning: inline RBS' "$tmp/w.err")" = 1 ] || { echo "inline-rbs-test: FAIL (desugared_warnings: expected one warning per unapplied comment, 1)"; cat "$tmp/w.err"; ok=0; };
if grep -q '__enum_' "$tmp/w.err"; then echo "inline-rbs-test: FAIL (desugared_warnings: a warning named a copy, not the method)"; ok=0; fi;
if $CC -O0 -Ilib "$tmp/w.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/w" 2>/dev/null; then
  "$tmp/w" > "$tmp/w.out" 2>/dev/null; cmp -s "$tmp/w.out" $IRB/desugared_warnings.expected || { echo "inline-rbs-test: FAIL (desugared_warnings.rb output differs from CRuby)"; ok=0; };
else echo "inline-rbs-test: FAIL (desugared_warnings.rb: C did not compile)"; ok=0; fi;
;;
dump_ast_malformed)
for m in --dump-ast --emit-types --emit-rbs; do for tp in syntax_error_rbs=3:13; do
  t=${tp%%=*}; pos=${tp#*=};
  if "$SPINEL" $IRB/$t.rb $m -o "$tmp/m.out" >"$tmp/m.std" 2>"$tmp/m.err"; then echo "inline-rbs-test: FAIL ($t.rb $m: a malformed signature exited 0)"; ok=0;
  else grep -q "$t.rb:$pos: inline RBS syntax error" "$tmp/m.err" || { echo "inline-rbs-test: FAIL ($t.rb $m: the malformed signature was not reported at $pos)"; sed -n 1,5p "$tmp/m.err"; ok=0; }; fi;
done; done;
;;
contradiction_inline)
if "$SPINEL" $IRB/contradiction_inline.rb -c --no-line-map -o "$tmp/c.c" >"$tmp/c.err" 2>&1; then echo "inline-rbs-test: FAIL (annotations the program contradicts compiled)"; ok=0;
else for at in "9:@reading is declared Integer at [^ ]*contradiction_inline.rb:6 " "13:Meter#label is declared to return Integer at [^ ]*contradiction_inline.rb:12 " \
               "21:parameter n of scale is declared Integer at [^ ]*contradiction_inline.rb:15 "; do
  grep -q "contradiction_inline.rb:${at%%:*}: inline RBS annotation contradicted: ${at#*:}" "$tmp/c.err" || { echo "inline-rbs-test: FAIL (no contradiction at contradiction_inline.rb:${at%%:*} reported as the annotation's)"; sed -n 1,9p "$tmp/c.err"; ok=0; }; done;
  if grep -q 'seed contradicted' "$tmp/c.err"; then echo "inline-rbs-test: FAIL (a contradicted inline annotation was reported as an --rbs seed)"; ok=0; fi; fi;
if "$SPINEL" $IRB/contradiction_inline.rb --no-inline-rbs --rbs $IRB/sig/contradiction_inline -c --no-line-map -o "$tmp/r.c" >"$tmp/r.err" 2>&1; then echo "inline-rbs-test: FAIL (the same signatures through --rbs compiled)"; ok=0;
else [ "$(grep -c 'seed contradicted' "$tmp/r.err")" = 3 ] || { echo "inline-rbs-test: FAIL (the same signatures through --rbs did not give the three --rbs contradictions)"; sed -n 1,9p "$tmp/r.err"; ok=0; }; fi;
;;
contradiction_param_reassign)
if "$SPINEL" $IRB/contradiction_param_reassign.rb -c --no-line-map -o "$tmp/c.c" >"$tmp/c.err" 2>&1; then echo "inline-rbs-test: FAIL (a parameter its annotation declares, reassigned another family's value, compiled)"; ok=0;
else grep -q "contradiction_param_reassign.rb:8: inline RBS annotation contradicted: parameter s is declared String at [^ ]*contradiction_param_reassign.rb:6 but this assigns Integer" "$tmp/c.err" || { echo "inline-rbs-test: FAIL (an Integer assigned to an annotated String parameter was not reported as the annotation's)"; sed -n 1,5p "$tmp/c.err"; ok=0; }; fi;
grep -q "contradiction_param_reassign.rb:14: inline RBS annotation contradicted: parameter s is declared String at [^ ]*contradiction_param_reassign.rb:12 but this assigns Foo" "$tmp/c.err" || { echo "inline-rbs-test: FAIL (an object assigned to an annotated String parameter was not reported)"; sed -n 1,5p "$tmp/c.err"; ok=0; };
;;
contradiction_io_new)
if "$SPINEL" $IRB/contradiction_io_new.rb -c --no-line-map -o "$tmp/c.c" >"$tmp/c.err" 2>&1; then echo "inline-rbs-test: FAIL (a program class passed to an IO annotation compiled)"; ok=0;
else grep -q "contradiction_io_new.rb:16: inline RBS annotation contradicted: parameter io of initialize is declared IO at [^ ]*contradiction_io_new.rb:9 but this call passes Other" "$tmp/c.err" || { echo "inline-rbs-test: FAIL (an IO annotation a program class contradicts was not reported as the annotation's)"; sed -n 1,5p "$tmp/c.err"; ok=0; }; fi;
;;
objarray_boxed)
"$SPINEL" $IRB/objarray_boxed.rb -c --no-line-map -o "$tmp/o.c" 2>"$tmp/o.err" || { echo "inline-rbs-test: FAIL (objarray_boxed did not compile)"; sed -n 1,3p "$tmp/o.err"; ok=0; };
grep -q 'objarray_boxed.rb:11:[0-9:]* warning: inline RBS: the type of Box @items is not applied' "$tmp/o.err" || { echo "inline-rbs-test: FAIL (an Array[Foo] annotation the array cannot honour was not reported at its line)"; sed -n 1,3p "$tmp/o.err"; ok=0; };
if grep -q 'warning: --rbs' "$tmp/o.err"; then echo "inline-rbs-test: FAIL (an inline annotation was reported as --rbs)"; ok=0; fi;
irb_ignored "objarray_boxed.rb";
if $CC -O0 -Ilib "$tmp/o.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/o" 2>/dev/null; then
  "$tmp/o" > "$tmp/o.out" 2>/dev/null; cmp -s "$tmp/o.out" $IRB/objarray_boxed.expected || { echo "inline-rbs-test: FAIL (objarray_boxed output differs from CRuby)"; ok=0; };
else echo "inline-rbs-test: FAIL (objarray_boxed: C did not compile)"; ok=0; fi;
;;
*) echo "inline-rbs-test: FAIL (no check named $CASE_NAME)"; ok=0 ;;
esac; } > "$tmp/log" 2>&1;
if [ ! -f "$tmp/log" ] || [ -s "$tmp/log" ]; then cat "$tmp/log" || ok=0; fi
rm -rf "$tmp"
trap - EXIT INT TERM
echo "$ok" > "$OUT_FILE"
