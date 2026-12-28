#!/bin/sh
# Decision registry and `--decisions` / `--decisions-log` suite (`make decisions-test`).

SPINEL="${SPINEL:-bin/spinel}"
DECISION_KINDS="${DECISION_KINDS:-}"
DECISION_TESTS="${DECISION_TESTS:-}"
TIMEOUT10="${TIMEOUT10:-build/spinel-timeout 10}"
TIMEOUT60="${TIMEOUT60:-build/spinel-timeout 60}"

TMPBASE="${TMPDIR:-/tmp}"
TMPBASE="${TMPBASE%/}"
tmp=$(mktemp -d "${TMPBASE}/spinel-decisions.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT
trap 'rm -rf "$tmp"; trap - EXIT; exit 130' INT
trap 'rm -rf "$tmp"; trap - EXIT; exit 143' TERM
ok=1
: > "$tmp/none";
if "$SPINEL" --decisions="$tmp/absent" test/fixtures/decisions/sites.rb -c -o "$tmp/o.c" >"$tmp/o.out" 2>&1; then
  echo "decisions-test: FAIL (an allow-list that cannot be read was taken for an empty one)"; ok=0;
else grep -q "cannot read decisions file '$tmp/absent'" "$tmp/o.out" ||
  { echo "decisions-test: FAIL (an unreadable allow-list refused without naming it)"; sed -n 1,3p "$tmp/o.out"; ok=0; }; fi;
for l in "$tmp" ""; do
  if "$SPINEL" --decisions="$l" test/fixtures/decisions/sites.rb -c -o "$tmp/o.c" >/dev/null 2>&1; then
    echo "decisions-test: FAIL (--decisions='$l', a directory or no name, was taken for a list)"; ok=0; fi;
done;
printf 'puts 1\n' > "$tmp/one.rb"; echo root-frame@stale > "$tmp/one.log";
"$SPINEL" --decisions-log="$tmp/one.log" "$tmp/one.rb" -c -o "$tmp/o.c" >/dev/null 2>&1 && [ ! -s "$tmp/one.log" ] ||
  { echo "decisions-test: FAIL (a program that takes no decision left a log)"; ok=0; };
cp "$tmp/one.rb" "$tmp/src.rb";
if "$SPINEL" --decisions-log="$tmp/src.rb" "$tmp/src.rb" -c -o "$tmp/o.c" >"$tmp/o.out" 2>&1; then
  echo "decisions-test: FAIL (a log named as the source was written)"; ok=0; fi;
cmp -s "$tmp/one.rb" "$tmp/src.rb" && grep -q "refusing to overwrite '$tmp/src.rb'" "$tmp/o.out" ||
  { echo "decisions-test: FAIL (a log named as the source was written over it)"; ok=0; };
"$SPINEL" --force --decisions-log="$tmp/src.rb" "$tmp/src.rb" -c -o "$tmp/o.c" >/dev/null 2>&1 && [ ! -s "$tmp/src.rb" ] ||
  { echo "decisions-test: FAIL (--force did not let a log replace a file that is not one)"; ok=0; };
printf 'p@x\n' > "$tmp/src.rb";
"$SPINEL" --decisions-log="$tmp/src.rb" "$tmp/one.rb" -c -o "$tmp/o.c" >/dev/null 2>&1;
[ "$(cat "$tmp/src.rb")" = 'p@x' ] || { echo "decisions-test: FAIL (a file that opens with a word and @, not a kind, was taken for a log)"; ok=0; };
$TIMEOUT10 "$SPINEL" --decisions-log=/dev/stdout test/gc_root_elided_array_slot.rb -c -o "$tmp/o.c" 2>/dev/null | grep -qx 'root-frame@main' ||
  { echo "decisions-test: FAIL (a log sent to a pipe did not arrive)"; ok=0; };
"$SPINEL" test/fixtures/decisions/frame_and_receiver_test.rb -c -o "$tmp/fa.c" >/dev/null 2>&1 &&
  ! grep -q 'SP_GC_ROOT_RBVAL(_t' "$tmp/fa.c" && grep -q 'sp_RbVal v\[' "$tmp/fa.c" ||
  { echo "decisions-test: FAIL (a receiver temp tested as '&& _t1' kept a registered root, not a slot of the frame)"; ok=0; };
"$SPINEL" test/fixtures/decisions/frame_and_receiver_test.rb -o "$tmp/fa" >/dev/null 2>&1 &&
  [ "$(SPINEL_GC_STRESS=2 $TIMEOUT10 "$tmp/fa" 2>&1)" = "$(printf 'true\ntrue')" ] ||
  { echo "decisions-test: FAIL (the program whose receiver temp is a slot of the frame does not answer true, true under SPINEL_GC_STRESS=2)"; ok=0; };
"$SPINEL" test/fixtures/decisions/builtin_split_narrowed.rb -c -o "$tmp/bs.c" >/dev/null 2>&1 &&
  [ "$(grep -c 'sp_poly_class_name_id(' "$tmp/bs.c")" = 1 ] && grep 'sp_poly_class_name_id(' "$tmp/bs.c" | grep -qE '== -120[^0-9]' && grep -q 'sp_message()' "$tmp/bs.c" ||
  { echo "decisions-test: FAIL (a boxed send tested builtin classes its receiver cannot be, or dropped the one it may be)"; ok=0; };
"$SPINEL" test/type_clone_by_arg.rb -c --no-line-map -o "$tmp/tc.c" >/dev/null 2>&1 &&
  [ "$(grep -Ec '^static (inline SP_ALWAYS_INLINE )?sp_RbVal sp_SR_s_number_ts[0-9]*\(.*;' "$tmp/tc.c")" = 1 ] &&
  ! grep -Eq '^static (inline SP_ALWAYS_INLINE )?sp_RbVal sp_SR_s_rand_ts[0-9]*\(' "$tmp/tc.c" && grep -q '^static .*sp_int sp_SR_s_below(sp_int ' "$tmp/tc.c" ||
  { echo "decisions-test: FAIL (a type clone of SR.number or SR.rand other than the Integer Range one answers a boxed value)"; ok=0; };
n=$(printf 'm%0700d' 0);
printf 'class Sprites\n  def initialize; @s = [[1, 2], [3]]; end\n  def %sa(i) = @s[i].size\n  def %sb(i) = @s[i].first\nend\ns = Sprites.new\np s.%sa(0), s.%sb(1)\n' $n $n $n $n > "$tmp/long.rb";
"$SPINEL" --decisions-log="$tmp/long.keys" "$tmp/long.rb" -c -o "$tmp/o.c" >/dev/null 2>&1;
grep -q "#${n}a$" "$tmp/long.keys" && grep -q "#${n}b$" "$tmp/long.keys" ||
  { echo "decisions-test: FAIL (two methods whose names differ after 700 characters do not each have a key)"; ok=0; };
for f in $DECISION_TESTS; do
  t=${f##*/}; t=$tmp/${t%.rb};
  "$SPINEL" $f -c -o "$t.c" >/dev/null 2>&1 && cp "$t.c" "$t.plain" &&
  "$SPINEL" --decisions-log="$t.log" $f -c -o "$t.c" >/dev/null 2>&1 && cp "$t.c" "$t.logged" &&
  "$SPINEL" --decisions="$t.log" --decisions-log="$t.log2" $f -c -o "$t.c" >/dev/null 2>&1 ||
    { echo "decisions-test: FAIL ($f does not compile)"; ok=0; continue; };
  cmp -s "$t.plain" "$t.logged" || { echo "decisions-test: FAIL ($f: writing the log changed the C)"; ok=0; };
  cmp -s "$t.plain" "$t.c" && cmp -s "$t.log" "$t.log2" ||
    { echo "decisions-test: FAIL ($f: a compile given its own log is not the compile that wrote it)"; ok=0; };
  "$SPINEL" --decisions="$tmp/none" --decisions-log="$t.log0" $f -o "$t.bin" >/dev/null 2>&1 ||
    { echo "decisions-test: FAIL ($f does not build with every decision denied)"; ok=0; continue; };
  [ ! -s "$t.log0" ] || { echo "decisions-test: FAIL ($f: an empty allow-list still took $(sed -n 1p "$t.log0"))"; ok=0; };
  for stress in 0 1; do
    if [ $stress = 1 ]; then SPINEL_GC_STRESS=1 $TIMEOUT60 "$t.bin" > "$t.out" 2>/dev/null;
    else $TIMEOUT60 "$t.bin" > "$t.out" 2>/dev/null; fi; rc=$?;
    [ $rc -eq 0 ] && cmp -s "$t.out" $f.expected ||
      { echo "decisions-test: FAIL ($f is wrong with every decision denied, SPINEL_GC_STRESS=$stress, exit $rc)"; ok=0; };
  done;
done;
cat "$tmp"/*.log | sed 's/@.*//' | sort -u | tr '\n' ' ' > "$tmp/kinds";
[ "$(cat "$tmp/kinds")" = "$(echo $DECISION_KINDS) " ] ||
  { echo "decisions-test: FAIL (kinds logged: $(cat "$tmp/kinds"); a kind is not covered, or not listed in DECISION_KINDS)"; ok=0; };
for k in $DECISION_KINDS; do
  grep -q "^| \`$k\` |" tools/README.md || { echo "decisions-test: FAIL ($k has no row in tools/README.md)"; ok=0; };
  echo "$k" | grep -Eq '^[a-z]+(-[a-z]+)+$' ||
    { echo "decisions-test: FAIL ($k is not lowercase words joined by hyphens: a log that opens with it would not be replaced)"; ok=0; };
  hit=0;
  for f in $DECISION_TESTS; do
    t=${f##*/}; t=$tmp/${t%.rb};
    grep -q "^$k@" "$t.log" || continue;
    grep -v "^$k@" "$t.log" > "$t.allow";
    "$SPINEL" --decisions="$t.allow" $f -c -o "$t.c" >/dev/null 2>&1 && ! cmp -s "$t.plain" "$t.c" && hit=1;
  done;
  [ $hit = 1 ] || { echo "decisions-test: FAIL (denying every $k changes no program's C)"; ok=0; };
done;
t=$tmp/gc_root_elided_array_slot; f=test/gc_root_elided_array_slot.rb;
for k in 'root-elide@Sprites#pixel:s' 'root-elide@Lut#load:@lut' 'gc-save@Lut#load' 'root-frame@main'; do
  grep -qxF "$k" "$t.log" || { echo "decisions-test: FAIL ($f took no $k)"; ok=0; };
done;
grep -Ev '^(root-elide|root-frame|inline-force|pd-hoist)@' "$t.log" > "$t.allow";
"$SPINEL" --decisions="$t.allow" $f -c -o "$t.c" >/dev/null 2>&1 && cp "$t.c" "$t.denied" &&
SPINEL_NO_PD_HOIST=1 "$SPINEL" --line-map --no-root-elision --no-root-frame --no-inline-hot $f -c -o "$t.c" >/dev/null 2>&1 &&
cmp -s "$t.denied" "$t.c" ||
  { echo "decisions-test: FAIL (denying the kinds that have a switch does not emit what the switches emit)"; ok=0; };
printf '# only this one\n\nroot-frame@Sprites#place\n' > "$t.allow";
"$SPINEL" --decisions="$t.allow" --decisions-log="$t.log1" $f -c -o "$t.c" >/dev/null 2>&1;
[ "$(cat "$t.log1")" = 'root-frame@Sprites#place' ] && [ "$(grep -c 'SP_GC_ROOT_FRAME(_gcf)' "$t.c")" = 1 ] ||
  { echo "decisions-test: FAIL (an allow-list of one method's root frame gave: $(tr '\n' ' ' < "$t.log1"))"; ok=0; };
t=$tmp/nil_narrowing; f=test/nil_narrowing.rb; k='nn-read@test/nil_narrowing.rb:40:8:v';
grep -vxF "$k" "$t.log" > "$t.allow";
"$SPINEL" --decisions="$t.allow" $f -c -o "$t.c" >/dev/null 2>&1;
[ "$(grep -oF 'sp_oint_val(' "$t.c" | wc -l)" -eq $(( $(grep -oF 'sp_oint_val(' "$t.plain" | wc -l) + 1 )) ] ||
  { echo "decisions-test: FAIL (denying $k did not put back that one read's nil check)"; ok=0; };
rm -rf "$tmp";
[ $ok = 1 ] && echo "decisions-test: pass" || exit 1
