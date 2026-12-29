#!/bin/sh
# Rescued-exception backtrace test suite (`make backtrace-test`).

SPINEL="${SPINEL:-bin/spinel}"

TMPBASE="${TMPDIR:-/tmp}"
TMPBASE="${TMPBASE%/}"
tmp=$(mktemp -d "${TMPBASE}/spinel-bt.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT
trap 'rm -rf "$tmp"; trap - EXIT; exit 130' INT
trap 'rm -rf "$tmp"; trap - EXIT; exit 143' TERM
ok=1
"$SPINEL" --debug --no-inline-hot test/backtrace/rescued_chain.rb -o "$tmp/bt" >/dev/null 2>&1 ||
  { echo "backtrace-test: FAIL (compile)"; rm -rf "$tmp"; exit 1; };
"$tmp/bt" > "$tmp/out" 2>&1;
grep -q "ArgumentError: bad -1" "$tmp/out" || { echo "backtrace-test: FAIL (the rescue did not run)"; ok=0; };
for f in "Feeder#inner" "Feeder#feed" "Driver#run"; do
  grep -q "$f" "$tmp/out" || { echo "backtrace-test: FAIL (#4310: frame $f missing from a rescued backtrace)"; ok=0; };
done;
[ "$(grep -c "rescued_chain.rb" "$tmp/out")" -ge 4 ] ||
  { echo "backtrace-test: FAIL (#4310: fewer than 4 frames)"; cat "$tmp/out"; ok=0; };
head -2 "$tmp/out" | tail -1 | grep -q "Feeder#inner" ||
  { echo "backtrace-test: FAIL (#4310: the raising frame is not first)"; cat "$tmp/out"; ok=0; };
if [ "$(uname)" = Darwin ]; then
  SPINEL_BT_WALK=1 "$tmp/bt" > "$tmp/walk.out" 2>&1;
  cmp -s "$tmp/out" "$tmp/walk.out" ||
    { echo "backtrace-test: FAIL (#9930: the frame-pointer walk answers other frames)"; cat "$tmp/walk.out"; ok=0; };
fi;
"$SPINEL" --debug --no-inline-hot test/backtrace/pass_through_rescue.rb -o "$tmp/pt" >/dev/null 2>&1 ||
  { echo "backtrace-test: FAIL (compile pass_through_rescue)"; ok=0; };
"$tmp/pt" > "$tmp/pt.out" 2>&1;
for f in "Chain#inner" "Chain#mid" "Chain#outer" "Chain#top"; do
  grep -q "$f" "$tmp/pt.out" || { echo "backtrace-test: FAIL (#5084: frame $f cut by a rescue that did not match)"; cat "$tmp/pt.out"; ok=0; };
done;
"$SPINEL" --debug --no-inline-hot test/backtrace/ensure_frames.rb -o "$tmp/ef" >/dev/null 2>&1 ||
  { echo "backtrace-test: FAIL (compile ensure_frames)"; ok=0; };
"$tmp/ef" > "$tmp/ef.out" 2>&1;
cmp -s "$tmp/ef.out" test/backtrace/ensure_frames.rb.expected ||
  { echo "backtrace-test: FAIL (ensure lost or replaced the original frames)"; cat "$tmp/ef.out"; ok=0; };
"$SPINEL" --debug --no-inline-hot test/backtrace/ensure_uncaught.rb -o "$tmp/eu" >/dev/null 2>&1 ||
  { echo "backtrace-test: FAIL (compile ensure_uncaught)"; ok=0; };
"$tmp/eu" > "$tmp/eu.out" 2>&1; status=$?;
[ "$status" -eq 1 ] && head -1 "$tmp/eu.out" | grep -q "ensure_uncaught.rb:\([0-9]*:\)\{0,1\}in .boom': boom (RuntimeError)" ||
  { echo "backtrace-test: FAIL (uncaught exception lost the raising frame)"; cat "$tmp/eu.out"; ok=0; };
"$tmp/eu" reraise > "$tmp/er.out" 2>&1; status=$?;
[ "$status" -eq 1 ] && head -1 "$tmp/er.out" | grep -q "ensure_uncaught.rb:\([0-9]*:\)\{0,1\}in .boom': boom (RuntimeError)" ||
  { echo "backtrace-test: FAIL (bare raise inside ensure lost the raising frame)"; cat "$tmp/er.out"; ok=0; };
"$SPINEL" --debug --no-inline-hot test/backtrace/required_main.rb -o "$tmp/rq" >/dev/null 2>&1 ||
  { echo "backtrace-test: FAIL (compile required_main)"; ok=0; };
"$tmp/rq" > "$tmp/rq.out" 2>&1;
l3=; l17=; case "$(uname -s)" in Linux|Darwin|FreeBSD|OpenBSD) l3=3:; l17=17:;; esac;
for f in "required_lib.rb:${l3}in .Lib#inner'" "required_lib.rb:\([0-9]*:\)\{0,1\}in .Lib#boom'" "required_lib.rb:\([0-9]*:\)\{0,1\}in .Lib.go'" "required_main.rb:\([0-9]*:\)\{0,1\}in .Top#run'" "required_lib.rb:${l17}in .lib_inner'" "required_lib.rb:\([0-9]*:\)\{0,1\}in .lib_outer'" "required_main.rb:\([0-9]*:\)\{0,1\}in .entry_run'"; do
  grep -q "$f" "$tmp/rq.out" || { echo "backtrace-test: FAIL (#7658: no frame $f)"; cat "$tmp/rq.out"; ok=0; };
done;
grep -qE "required_main.rb:([0-9]*:)?in .(Lib|lib_)" "$tmp/rq.out" && { echo "backtrace-test: FAIL (#7658: a Lib frame names the entry script)"; cat "$tmp/rq.out"; ok=0; };
case "$(uname -s)" in Linux|Darwin|FreeBSD|OpenBSD)
  "$SPINEL" --debug --no-inline-hot test/backtrace/block_frames.rb -o "$tmp/bf" >/dev/null 2>&1 ||
    { echo "backtrace-test: FAIL (compile block_frames)"; ok=0; };
  "$tmp/bf" > "$tmp/bf.out" 2>&1;
  for f in "block_frames.rb:14:in .block in Runner#run'" "block_frames.rb:16:in .block (2 levels) in Runner#run'" \
           "block_frames.rb:20:in .block (3 levels) in Runner#run'" "block_frames.rb:29:in .block in <main>'" \
           "block_frames.rb:31:in .block in <main>'" "block_frames_lib.rb:2:in .block in lib_blocks'"; do
    grep -q "$f" "$tmp/bf.out" || { echo "backtrace-test: FAIL (a frame inside a block: no $f)"; cat "$tmp/bf.out"; ok=0; };
  done;
  "$SPINEL" --debug --no-inline-hot test/backtrace/joint_guard_line.rb -o "$tmp/jg" >/dev/null 2>&1 ||
    { echo "backtrace-test: FAIL (compile joint_guard_line)"; ok=0; };
  "$tmp/jg" > "$tmp/jg.out" 2>&1;
  grep -q "joint_guard_line.rb:8:in .upd'" "$tmp/jg.out" ||
    { echo "backtrace-test: FAIL (a joint guard's first index raised under another statement's line)"; cat "$tmp/jg.out"; ok=0; };
  "$SPINEL" --debug --no-inline-hot test/backtrace/repeated_raise.rb -o "$tmp/rr" >/dev/null 2>&1 ||
    { echo "backtrace-test: FAIL (compile repeated_raise)"; ok=0; };
  "$tmp/rr" > "$tmp/rr.out" 2>&1;
  for f in "repeated_raise.rb:10:in .find'" "repeated_raise.rb:11:in .block in find'" "repeated_raise.rb:13:in .lookup'" "^same$" "^fast$"; do
    grep -q "$f" "$tmp/rr.out" || { echo "backtrace-test: FAIL (repeated raises: no $f; each one's lines asked of addr2line again?)"; cat "$tmp/rr.out"; ok=0; };
  done;;
esac;
"$SPINEL" -g test/backtrace/cold_split.rb -o "$tmp/cs" >/dev/null 2>&1 ||
  { echo "backtrace-test: FAIL (compile cold_split)"; ok=0; };
"$tmp/cs" > "$tmp/cs.out" 2>&1;
grep -q "in .Spike[.]inner'" "$tmp/cs.out" ||
  { echo "backtrace-test: FAIL (-g: no Spike.inner frame)"; cat "$tmp/cs.out"; ok=0; };
case "$(uname -s)" in Linux|Darwin)
  [ "$(grep -c "in .Spike[.]inner'" "$tmp/cs.out")" -lt 2 ] || grep -q "cold_split.rb:15:in .Spike[.]inner'" "$tmp/cs.out" ||
    { echo "backtrace-test: FAIL (-g: Spike.inner is in two frames and none is at the raising line 15)"; cat "$tmp/cs.out"; ok=0; };;
esac;
[ -z "$(uniq -d "$tmp/cs.out")" ] ||
  { echo "backtrace-test: FAIL (-g: one frame named twice in a row, again for its cold piece)"; cat "$tmp/cs.out"; ok=0; };
grep -qE "in .[^']*[.](cold|part|isra|constprop)" "$tmp/cs.out" &&
  { echo "backtrace-test: FAIL (-g: a frame keeps the C compiler's clone suffix)"; cat "$tmp/cs.out"; ok=0; };
case "$(uname -s)" in FreeBSD|OpenBSD)
  "$SPINEL" --debug --no-inline-hot --cc="${CC:-cc} -no-pie -fno-pie" test/backtrace/block_frames.rb -o "$tmp/np" >/dev/null 2>&1 ||
    { echo "backtrace-test: FAIL (compile block_frames, non-PIE)"; ok=0; };
  "$tmp/np" > "$tmp/np.out" 2>&1;
  for f in "block_frames.rb:14:in .block in Runner#run'" "block_frames.rb:29:in .block in <main>'" "block_frames_lib.rb:2:in .block in lib_blocks'"; do
    grep -q "$f" "$tmp/np.out" || { echo "backtrace-test: FAIL (a non-PIE executable: no $f)"; cat "$tmp/np.out"; ok=0; };
  done;;
esac;
case "$(uname -s)" in Linux|Darwin|FreeBSD|OpenBSD)
  "$SPINEL" --debug --no-inline-hot test/backtrace/chdir_before_raise.rb -o "$tmp/cb" >/dev/null 2>&1 ||
    { echo "backtrace-test: FAIL (compile chdir_before_raise)"; ok=0; };
  (cd "$tmp" && ./cb) > "$tmp/cb.out" 2>&1;
  for f in "chdir_before_raise.rb:8:in .block in Runner#run'" "chdir_before_raise.rb:15:in .<main>'"; do
    grep -q "$f" "$tmp/cb.out" || { echo "backtrace-test: FAIL (a program that changed its directory: no $f)"; cat "$tmp/cb.out"; ok=0; };
  done;
  mkdir -p "$tmp/cwd" "$tmp/one/cb" "$tmp/two" "$tmp/other";
  cp "$tmp/cb" "$tmp/cwd/cb"; cp "$tmp/cb" "$tmp/two/cb";
  "$SPINEL" --debug --no-inline-hot test/backtrace/block_frames.rb -o "$tmp/other/cb" >/dev/null 2>&1 ||
    { echo "backtrace-test: FAIL (compile block_frames as other/cb)"; ok=0; };
  for pv in ":$tmp/other:$PATH" "$PATH:" "/nonexistent::$tmp/other:$PATH" "$tmp/nonexistent:$PATH:"; do
    (cd "$tmp/cwd" && PATH="$pv" cb) > "$tmp/pc.out" 2>&1;
    grep -q "chdir_before_raise.rb:15:in .<main>'" "$tmp/pc.out" ||
      { echo "backtrace-test: FAIL (found by name through an empty PATH component in \"$pv\": no line)"; cat "$tmp/pc.out"; ok=0; };
  done;
  (cd "$tmp" && PATH="$tmp/one:$tmp/two:$PATH" cb) > "$tmp/pd.out" 2>&1;
  grep -q "chdir_before_raise.rb:15:in .<main>'" "$tmp/pd.out" ||
    { echo "backtrace-test: FAIL (found by name past a directory of the same name: no line)"; cat "$tmp/pd.out"; ok=0; };;
esac;
case "$(uname -s)" in Linux|Darwin)
  "$SPINEL" -g test/backtrace/unread_rescue.rb -o "$tmp/ur" >/dev/null 2>&1 ||
    { echo "backtrace-test: FAIL (compile unread_rescue)"; ok=0; };
  mkdir -p "$tmp/ask";
  for t in atos addr2line; do printf '#!/bin/sh\ntouch "%s/asked"\n' "$tmp" > "$tmp/ask/$t"; chmod +x "$tmp/ask/$t"; done;
  PATH="$tmp/ask:$PATH" "$tmp/ur" > "$tmp/ur.out" 2>&1;
  [ "$(cat "$tmp/ur.out")" = "rescued" ] && [ ! -e "$tmp/asked" ] ||
    { echo "backtrace-test: FAIL (a rescue that reads no backtrace named its frames)"; cat "$tmp/ur.out"; ok=0; };
  PATH="$tmp/ask:$PATH" "$tmp/ur" read > "$tmp/ur.out" 2>&1;
  [ -e "$tmp/asked" ] ||
    { echo "backtrace-test: FAIL (a read backtrace named no frame)"; cat "$tmp/ur.out"; ok=0; };;
esac;
rm -rf "$tmp";
if [ $ok -eq 1 ]; then echo "backtrace-test: pass"; else exit 1; fi
