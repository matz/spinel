#!/bin/sh
# Native extension / shared-library ABI test suite (`make ext-test`).

SPINEL="${SPINEL:-bin/spinel}"
CC="${CC:-cc}"
SP_RT_LIB="${SP_RT_LIB:-lib/libspinel_rt.a}"
SP_RT_MT_LIB="${SP_RT_MT_LIB:-lib/libspinel_rt_mt.a}"
SP_RT_PIC_LIB="${SP_RT_PIC_LIB:-lib/libspinel_rt_pic.a}"
SP_RT_MT_PIC_LIB="${SP_RT_MT_PIC_LIB:-lib/libspinel_rt_mt_pic.a}"
MT_DEF="${MT_DEF:--DSP_THREADS -ftls-model=initial-exec}"
TIMEOUT10="${TIMEOUT10:-build/spinel-timeout 10}"
LDFLAGS="${LDFLAGS:-}"
DL_LIBS="${DL_LIBS:-}"
PLATFORM_FLAGS="${PLATFORM_FLAGS:-}"
PLATFORM_LIBS="${PLATFORM_LIBS:-}"
PLATFORM_OBJ="${PLATFORM_OBJ:-}"

TMPBASE="${TMPDIR:-/tmp}"
TMPBASE="${TMPBASE%/}"
tmp=$(mktemp -d "${TMPBASE}/spinel-ext.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT
trap 'rm -rf "$tmp"; trap - EXIT; exit 130' INT
trap 'rm -rf "$tmp"; trap - EXIT; exit 143' TERM
ok=1
"$SPINEL" test/ext/kernel.rb -c --no-line-map \
  --ext-init Init_ext_kernel \
  --ext-entry ExtKernel.triple,ExtKernel.shout,ExtKernel.total,ExtKernel.must_pos,ExtKernel.opt_inc,ExtKernel.label,ExtKernel.find_pos \
  -o "$tmp/k.c" >/dev/null 2>&1 || { echo "ext-test: FAIL (emission)"; ok=0; };
printf 'module M\n  def self.eat(a)\n    a.sort!\n  end\nend\nif __FILE__ == $0\n  M.eat([2, 1])\nend\n' > "$tmp/mut.rb";
if "$SPINEL" "$tmp/mut.rb" -c --no-line-map --ext-init spx_i --ext-entry M.eat -o "$tmp/m.c" >"$tmp/m.out" 2>&1; then
  echo "ext-test: FAIL (a parameter mutation compiled, R4)"; ok=0;
else grep -q "mutates its parameter" "$tmp/m.out" || { echo "ext-test: FAIL (R4 refused without saying why)"; sed -n 1,3p "$tmp/m.out"; ok=0; }; fi;
if [ $ok -eq 1 ]; then
  grep -q "int main" "$tmp/k.c" && { echo "ext-test: FAIL (main leaked into the library)"; ok=0; };
  grep -q "toplevel ran" "$tmp/k.c" || { echo "ext-test: FAIL (toplevel missing from init)"; ok=0; };
fi;
if [ $ok -eq 1 ]; then
  if $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/host.c "$tmp/k.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/host" 2>"$tmp/cc.err"; then
    "$tmp/host" > "$tmp/out" 2>&1; rc=$?;
    cmp -s "$tmp/out" test/ext/expected && [ $rc -eq 0 ] ||
      { echo "ext-test: FAIL (host output mismatch, or status $rc)"; diff -u test/ext/expected "$tmp/out" || true; ok=0; };
  else echo "ext-test: FAIL (host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/threads.rb -c --no-line-map --ext-init Init_ext_threads \
      --ext-entry ExtThreads.par,ExtThreads.bg -o "$tmp/t.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (threads emission)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS $MT_DEF -Ilib -I"$tmp" test/ext/threads_host.c "$tmp/t.c" "$SP_RT_MT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -lpthread -o "$tmp/thost" 2>"$tmp/cc.err"; then
    $TIMEOUT10 "$tmp/thost" > "$tmp/out" 2>&1; rc=$?;
    printf '60\n150\n1\n' | cmp -s - "$tmp/out" && [ $rc -eq 0 ] ||
      { echo "ext-test: FAIL (threads host output mismatch, or it hung, or status $rc)"; cat "$tmp/out"; ok=0; };
  else echo "ext-test: FAIL (threads host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/at_exit.rb -c --no-line-map --ext-init Init_ext_at_exit \
      --ext-entry ExtAtExit.go -o "$tmp/a.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (at_exit emission)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/at_exit_host.c "$tmp/a.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/ahost" 2>"$tmp/cc.err"; then
    "$tmp/ahost" > "$tmp/out" 2>&1; rc=$?;
    printf 'init returned\nentry 41\n42\nmain returns\nentry hook 41\ntoplevel hook\n' | cmp -s - "$tmp/out" && [ $rc -eq 3 ] ||
      { echo "ext-test: FAIL (at_exit hooks not run at host exit, or status $rc is not the host's 3)"; cat "$tmp/out"; ok=0; };
  else echo "ext-test: FAIL (at_exit host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  printf '#include <stdio.h>\n#include "ret.h"\nint main(void) { Init_return(); fprintf(stderr, "host\\n"); return 0; }\n' > "$tmp/return_host.c";
  if "$SPINEL" test/ext/at_exit_return.rb -c --no-line-map --ext-init Init_return -o "$tmp/ret.c" >"$tmp/ret.err" 2>&1 &&
     $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" "$tmp/return_host.c" "$tmp/ret.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/ret" 2>>"$tmp/ret.err"; then
    "$tmp/ret" > "$tmp/out" 2>&1; rc=$?;
    printf 'init ensured\nhost\nexit hook\nfinal\n' | cmp -s - "$tmp/out" && [ $rc -eq 0 ] ||
      { echo "ext-test: FAIL (early return from init)"; cat "$tmp/out"; ok=0; };
  else echo "ext-test: FAIL (init with ensure did not compile)"; sed -n 1,6p "$tmp/ret.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/marshal.rb -c --no-line-map --ext-init Init_ext_marshal \
      --ext-entry ExtMarshal.round_trip -o "$tmp/s.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (marshal emission)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/marshal_host.c "$tmp/s.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/shost" 2>"$tmp/cc.err"; then
    "$tmp/shost" > "$tmp/out" 2>&1; rc=$?;
    printf '[41, :sym, "str"]\n42\n' | cmp -s - "$tmp/out" && [ $rc -eq 0 ] ||
      { echo "ext-test: FAIL (a library that uses Marshal answered wrong, or status $rc)"; cat "$tmp/out"; ok=0; };
  else echo "ext-test: FAIL (the C of a library that uses Marshal did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/pic.rb -c --no-line-map --ext-init Init_ext_pic \
      --ext-entry ExtPic.triple,ExtPic.label,ExtPic.must_pos -o "$tmp/p.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (pic emission)"; ok=0;
  elif ! $CC -fPIC -shared -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" "$tmp/p.c" "$SP_RT_PIC_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/libpic.so" 2>"$tmp/cc.err"; then
    echo "ext-test: FAIL (the library did not link as a shared object over $SP_RT_PIC_LIB)"; sed -n 1,6p "$tmp/cc.err"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib test/ext/pic_host.c $PLATFORM_OBJ $LDFLAGS $DL_LIBS -o "$tmp/phost" 2>"$tmp/cc.err"; then
    "$tmp/phost" "$tmp/libpic.so" > "$tmp/out" 2>&1; rc=$?;
    printf '42\np0,p1,p2\np0,p1,p2,p3,p4\nraised ArgumentError: not positive: -3\nok 7\n' | cmp -s - "$tmp/out" && [ $rc -eq 0 ] ||
      { echo "ext-test: FAIL (the shared object's host output mismatch, or status $rc)"; cat "$tmp/out"; ok=0; };
  else echo "ext-test: FAIL (pic host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/threads.rb -c --no-line-map --ext-init Init_ext_threads \
      --ext-entry ExtThreads.par,ExtThreads.bg -o "$tmp/tp.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (threads emission for a shared object)"; ok=0;
  elif ! $CC -DSP_THREADS -fPIC -shared -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" "$tmp/tp.c" "$SP_RT_MT_PIC_LIB" $LDFLAGS $PLATFORM_LIBS -lm -lpthread -o "$tmp/libtp.so" 2>"$tmp/cc.err"; then
    echo "ext-test: FAIL (the threaded library did not link as a shared object over $SP_RT_MT_PIC_LIB)"; sed -n 1,6p "$tmp/cc.err"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS test/ext/threads_pic_host.c $PLATFORM_OBJ $LDFLAGS $DL_LIBS -o "$tmp/tphost" 2>"$tmp/cc.err"; then
    $TIMEOUT10 "$tmp/tphost" "$tmp/libtp.so" > "$tmp/out" 2>&1; rc=$?;
    printf '60\n150\n1\n' | cmp -s - "$tmp/out" && [ $rc -eq 0 ] ||
      { echo "ext-test: FAIL (the threaded shared object's host output mismatch, or it hung, or status $rc)"; cat "$tmp/out"; ok=0; };
  else echo "ext-test: FAIL (threads pic host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/pic_pkg.rb -c --no-line-map --ext-init Init_ext_pic_pkg \
      --ext-entry ExtPicPkg.dump,ExtPicPkg.sum -o "$tmp/q.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (pic_pkg emission)"; ok=0;
  else
    objs=$(sed -n 's|^/\* SPINEL_LINK_OBJ: \(.*\)\.o \*/$|\1_pic.o|p' "$tmp/q.c");
    if [ -z "$objs" ]; then echo "ext-test: FAIL (pic_pkg's C names no package object)"; ok=0;
    elif ! $CC -fPIC -shared -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" "$tmp/q.c" $objs "$SP_RT_PIC_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/libq.so" 2>"$tmp/cc.err"; then
      echo "ext-test: FAIL (a library requiring a package did not link as a shared object over $objs)"; sed -n 1,6p "$tmp/cc.err"; ok=0;
    elif $CC -O1 -w $PLATFORM_FLAGS -Ilib test/ext/pic_pkg_host.c $PLATFORM_OBJ $LDFLAGS $DL_LIBS -o "$tmp/qhost" 2>"$tmp/cc.err"; then
      "$tmp/qhost" "$tmp/libq.so" > "$tmp/out" 2>&1; rc=$?;
      printf '{"n":7,"list":[1,2,3]}\n16\n' | cmp -s - "$tmp/out" && [ $rc -eq 0 ] ||
        { echo "ext-test: FAIL (the package's shared object host output mismatch, or status $rc)"; cat "$tmp/out"; ok=0; };
    else echo "ext-test: FAIL (pic_pkg host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
  fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/late_new.rb -c --no-line-map --ext-init Init_ext_late_new \
      --ext-entry ExtLateNew.e -o "$tmp/l.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (late_new emission)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/late_new_host.c "$tmp/l.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/lhost" 2>"$tmp/cc.err"; then
    "$tmp/lhost" > "$tmp/out" 2>&1; rc=$?;
    printf '2\n3\n' | cmp -s - "$tmp/out" && [ $rc -eq 0 ] ||
      { echo "ext-test: FAIL (late_new host output mismatch, or status $rc)"; cat "$tmp/out"; ok=0; };
  else echo "ext-test: FAIL (late_new host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/class_from_host.rb -c --no-line-map --ext-init Init_ext_class_from_host \
      --ext-entry ExtClassFromHost.sample,ExtClassFromHost.build,ExtClassFromHost.look -o "$tmp/ch.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (class_from_host emission)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/class_from_host_host.c "$tmp/ch.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/chhost" 2>"$tmp/cc.err"; then
    "$tmp/chhost" > "$tmp/out" 2>&1; rc=$?;
    printf 'Item\n' | cmp -s - "$tmp/out" && [ $rc -eq 0 ] ||
      { echo "ext-test: FAIL (class_from_host host output mismatch, or status $rc)"; cat "$tmp/out"; ok=0; };
  else echo "ext-test: FAIL (class_from_host host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  "$SPINEL" test/ext/class_scalar_entry.rb -c --no-line-map --ext-init Init_ext_class_scalar_entry \
      --ext-entry ExtClassScalarEntry.run -o "$tmp/cs.c" >/dev/null 2>&1 && grep -Eq 'sp_int iv_n\b' "$tmp/cs.c" ||
    { echo "ext-test: FAIL (an entry that takes an Integer bound every initialize to a new on an unpinned class)"; ok=0; };
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/no_poly.rb -c --no-line-map --ext-init Init_ext_no_poly \
      -o "$tmp/np.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (no_poly emission)"; ok=0;
  elif ! grep -q '^#define SP_TU_NO_POLY_RENDER' "$tmp/np.c"; then
    echo "ext-test: FAIL (no_poly renders a value now; it no longer covers SP_TU_NO_POLY_RENDER)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/no_poly_host.c "$tmp/np.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/nphost" 2>"$tmp/cc.err"; then
    "$tmp/nphost" > "$tmp/out" 2>&1; rc=$?;
    printf 'loaded 42\ninit returned\n' | cmp -s - "$tmp/out" && [ $rc -eq 0 ] ||
      { echo "ext-test: FAIL (no_poly host output mismatch, or status $rc)"; cat "$tmp/out"; ok=0; };
  else echo "ext-test: FAIL (an ext-init library with no poly rendering did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/reopen_include.rb -c --no-line-map --ext-init Init_ext_reopen_include \
      --ext-entry ExtReopenMain.make --ext-class ExtReopenP -o "$tmp/r.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (reopen_include emission)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/reopen_include_host.c "$tmp/r.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/rhost" 2>"$tmp/cc.err"; then
    "$tmp/rhost" > "$tmp/out" 2>&1; rc=$?;
    printf 'b? -> true\nk -> 3\nnew/0 k/0 b?/0\n' | cmp -s - "$tmp/out" && [ $rc -eq 0 ] ||
      { echo "ext-test: FAIL (reopen_include host output mismatch, or status $rc)"; cat "$tmp/out"; ok=0; };
  else echo "ext-test: FAIL (reopen_include host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/top_def_over_kernel.rb -c --no-line-map --ext-init Init_ext_top_def \
      --ext-class ExtTopDef -o "$tmp/tk.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (top_def_over_kernel emission)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/top_def_over_kernel_host.c "$tmp/tk.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/tkhost" 2>"$tmp/cc.err"; then
    "$tmp/tkhost" > "$tmp/out" 2>&1; rc=$?;
    printf 'x -> 9\ny -> 4\nremake -> 3\ny -> 300\n' | cmp -s - "$tmp/out" && [ $rc -eq 0 ] ||
      { echo "ext-test: FAIL (top_def_over_kernel host output mismatch, or status $rc)"; cat "$tmp/out"; ok=0; };
  else echo "ext-test: FAIL (top_def_over_kernel host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/class_display.rb -c --no-line-map --ext-init Init_ext_show \
      --ext-class ExtShow -o "$tmp/cd.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (class_display emission)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/class_display_host.c "$tmp/cd.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/cdhost" 2>"$tmp/cc.err"; then
    "$tmp/cdhost" > "$tmp/out" 2>&1; rc=$?;
    printf 'shown <shown> astr ary int\n' | cmp -s - "$tmp/out" && [ $rc -eq 0 ] ||
      { echo "ext-test: FAIL (class_display host output mismatch, or status $rc)"; cat "$tmp/out"; ok=0; };
  else echo "ext-test: FAIL (class_display host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/rbs_object_array.rb -c --no-line-map --ext-init Init_ext_geo \
      --ext-entry ExtGeo.pts,ExtGeo.length -o "$tmp/g.c" >"$tmp/g.out" 2>&1; then
    echo "ext-test: FAIL (rbs_object_array emission)"; ok=0;
  elif grep -q "not applied" "$tmp/g.out"; then
    echo "ext-test: FAIL (a signature naming Array[Point] was not applied)"; grep "not applied" "$tmp/g.out" | head -2; ok=0;
  elif ! grep -Fq 'sp_ExtGeo_s_length(sp_PtrArray * lv_pts)' "$tmp/g.h" || ! grep -Fq 'sp_ExtGeo_s_pts(sp_int lv_n)' "$tmp/g.h"; then
    echo "ext-test: FAIL (an entry's Array[Point] parameter is no sp_PtrArray, or its Integer no sp_int)"; grep 'sp_ExtGeo_s_' "$tmp/g.h"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/rbs_object_array_host.c "$tmp/g.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/ghost" 2>"$tmp/cc.err"; then
    "$tmp/ghost" > "$tmp/out" 2>&1; rc=$?;
    printf '15.0\n' | cmp -s - "$tmp/out" && [ $rc -eq 0 ] ||
      { echo "ext-test: FAIL (rbs_object_array host output mismatch, or status $rc)"; cat "$tmp/out"; ok=0; };
  else echo "ext-test: FAIL (rbs_object_array host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/field_elems.rb -c --no-line-map --ext-init Init_ext_field_elems \
      --ext-entry ExtFieldElems.grid,ExtFieldElems.sum_x,ExtFieldElems.box,ExtFieldElems.count_done \
      -o "$tmp/f.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (field_elems emission)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/field_elems_host.c "$tmp/f.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/fhost" 2>"$tmp/cc.err"; then
    "$tmp/fhost" > "$tmp/out" 2>&1; rc=$?;
    printf '4\n2\n' | cmp -s - "$tmp/out" && [ $rc -eq 0 ] ||
      { echo "ext-test: FAIL (field_elems host output mismatch, or status $rc)"; cat "$tmp/out"; ok=0; };
  else echo "ext-test: FAIL (field_elems host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/methods.rb -c --no-line-map --ext-init Init_ext_methods \
      --ext-entry ExtMethods.make,ExtMethods.loud --ext-class all -o "$tmp/m.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (--ext-class emission)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/methods_host.c "$tmp/m.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/mhost" 2>"$tmp/cc.err"; then
    "$tmp/mhost" > "$tmp/out" 2>&1; rc=$?;
    cmp -s "$tmp/out" test/ext/expected_methods && [ $rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class host output mismatch, or status $rc)"; diff -u test/ext/expected_methods "$tmp/out" || true; ok=0; };
  else echo "ext-test: FAIL (--ext-class host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/all_builtins.rb -c --no-line-map --ext-init Init_ext_all_builtins \
      --ext-class all -o "$tmp/ab.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (all_builtins emission)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib test/ext/all_builtins_host.c "$tmp/ab.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/abhost" 2>"$tmp/cc.err"; then
    "$tmp/abhost" > "$tmp/out" 2>&1; rc=$?;
    printf '[1, 2]\n[1, 2, 3]\n[3, 3, 1, 1, 2, 2]\n' | cmp -s - "$tmp/out" && [ $rc -eq 0 ] ||
      { echo "ext-test: FAIL (--ext-class all lost a builtins/ method, or status $rc)"; cat "$tmp/out"; ok=0; };
  else echo "ext-test: FAIL (all_builtins host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
  if ! "$SPINEL" test/ext/all_builtins_process.rb -c --no-line-map --ext-init Init_ext_all_builtins_process \
      --ext-class all -o "$tmp/abp.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (all_builtins_process emission)"; ok=0;
  elif grep -q 'SPINEL_USES_THREADS\|"detach"' "$tmp/abp.c"; then
    echo "ext-test: FAIL (--ext-class all exported builtins/process_detach.rb's Process.detach)"; ok=0;
  fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/numeric_sub.rb -c --no-line-map --ext-init Init_ext_numeric_sub \
      --ext-entry ExtNumeric.make --ext-class ExtNumeric::Meters -o "$tmp/m.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (--ext-class emission of a Numeric subclass)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/numeric_sub_host.c "$tmp/m.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/nshost" 2>"$tmp/cc.err"; then
    "$tmp/nshost" > "$tmp/out" 2>&1; rc=$?;
    cmp -s "$tmp/out" test/ext/expected_numeric_sub && [ $rc -eq 0 ] || { echo "ext-test: FAIL (Numeric subclass host output mismatch, or status $rc)"; diff -u test/ext/expected_numeric_sub "$tmp/out" || true; ok=0; };
  else echo "ext-test: FAIL (Numeric subclass host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/names.rb -c --no-line-map --ext-init Init_ext_names \
      --ext-entry ExtNames.make --ext-class ExtNames::Item -o "$tmp/m.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (--ext-class names emission)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/names_host.c "$tmp/m.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/nmhost" 2>"$tmp/cc.err"; then
    "$tmp/nmhost" > "$tmp/out" 2>&1; rc=$?;
    cmp -s "$tmp/out" test/ext/expected_names && [ $rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class names host output mismatch, or status $rc)"; diff -u test/ext/expected_names "$tmp/out" || true; ok=0; };
  else echo "ext-test: FAIL (--ext-class names host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/methods_sub.rb -c --no-line-map --ext-init Init_ext_methods_sub \
      --ext-entry ExtSub.make --ext-class ExtSub::Sub -o "$tmp/m.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (--ext-class subclass emission)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/methods_sub_host.c "$tmp/m.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/mshost" 2>"$tmp/cc.err"; then
    "$tmp/mshost" > "$tmp/out" 2>&1; rc=$?;
    cmp -s "$tmp/out" test/ext/expected_methods_sub && [ $rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class subclass host output mismatch, or status $rc)"; diff -u test/ext/expected_methods_sub "$tmp/out" || true; ok=0; };
  else echo "ext-test: FAIL (--ext-class subclass host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/classes.rb -c --no-line-map --ext-init Init_ext_classes \
      --ext-entry ExtClasses.new_list,ExtClasses.add,ExtClasses.pt,ExtClasses.oops -o "$tmp/c.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (class-typed entries emission)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/classes_host.c "$tmp/c.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/chost" 2>"$tmp/cc.err"; then
    "$tmp/chost" > "$tmp/out" 2>&1; rc=$?;
    printf '2\n3 6\nOops bad\n' | cmp -s - "$tmp/out" && [ $rc -eq 0 ] ||
      { echo "ext-test: FAIL (class-typed entries host output mismatch, or status $rc)"; cat "$tmp/out"; ok=0; };
  else echo "ext-test: FAIL (class-typed entries host C did not compile against the header alone)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/methods_opt.rb -c --no-line-map --ext-init Init_ext_methods_opt \
      --ext-entry ExtOpt.make --ext-class ExtOpt::Rel -o "$tmp/m.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (--ext-class optional parameter emission)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/methods_opt_host.c "$tmp/m.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/mohost" 2>"$tmp/cc.err"; then
    "$tmp/mohost" > "$tmp/out" 2>&1; rc=$?;
    cmp -s "$tmp/out" test/ext/expected_methods_opt && [ $rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class optional parameter host output mismatch, or status $rc)"; diff -u test/ext/expected_methods_opt "$tmp/out" || true; ok=0; };
  else echo "ext-test: FAIL (--ext-class optional parameter host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/methods_blk.rb -c --no-line-map --ext-init Init_ext_methods_blk \
      --ext-entry ExtBlk.make --ext-class ExtBlk::Rel -o "$tmp/b.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (--ext-class block emission)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/methods_blk_host.c "$tmp/b.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/bhost" 2>"$tmp/cc.err"; then
    "$tmp/bhost" > "$tmp/out" 2>&1; rc=$?;
    cmp -s "$tmp/out" test/ext/expected_methods_blk && [ $rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class block host output mismatch, or status $rc)"; diff -u test/ext/expected_methods_blk "$tmp/out" || true; ok=0; };
    SPINEL_GC_STRESS=1 "$tmp/bhost" > "$tmp/out" 2>&1; rc=$?;
    cmp -s "$tmp/out" test/ext/expected_methods_blk && [ $rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class block host output mismatch under GC stress, or status $rc)"; diff -u test/ext/expected_methods_blk "$tmp/out" || true; ok=0; };
  else echo "ext-test: FAIL (--ext-class block host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/methods_new.rb -c --no-line-map --ext-init Init_ext_methods_new \
      --ext-entry ExtNew.sample,ExtNew.lazy,ExtNew.oops \
      --ext-class ExtNew::Point,ExtNew::Opt,ExtNew::Bare,ExtNew::Kid,ExtNew::Own,ExtNew::Blk,ExtNew::Lazy,ExtNew::Deep,ExtNew::Oops,ExtNew::Kw,ExtNew::Mixed,ExtNew::Inner::Point,ExtNew::Inner::Kid,ExtNew::Home::Room,ExtNew::Priv,ExtNew::Same,ExtNew::Single,ExtNew::Custom,ExtNew::Under,ExtNew::Meta,ExtNew::Far,ExtNew::Shy,ExtNew::FromRoot \
      -o "$tmp/n.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (--ext-class new emission)"; ok=0;
  elif $CC -O1 -w -Ilib -I"$tmp" test/ext/methods_new_host.c "$tmp/n.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/nhost" 2>"$tmp/cc.err"; then
    "$tmp/nhost" > "$tmp/out" 2>&1; rc=$?;
    cmp -s "$tmp/out" test/ext/expected_methods_new && [ $rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class new host output mismatch, or status $rc)"; diff -u test/ext/expected_methods_new "$tmp/out" || true; ok=0; };
    SPINEL_GC_STRESS=1 "$tmp/nhost" > "$tmp/out" 2>&1; rc=$?;
    cmp -s "$tmp/out" test/ext/expected_methods_new && [ $rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class new host output mismatch under GC stress, or status $rc)"; diff -u test/ext/expected_methods_new "$tmp/out" || true; ok=0; };
  else echo "ext-test: FAIL (--ext-class new host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/methods_kw.rb -c --no-line-map --ext-init Init_ext_methods_kw \
      --ext-class all -o "$tmp/k.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (--ext-class keyword emission)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/methods_kw_host.c "$tmp/k.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/kwhost" 2>"$tmp/cc.err"; then
    "$tmp/kwhost" > "$tmp/out" 2>&1; rc=$?;
    cmp -s "$tmp/out" test/ext/expected_methods_kw && [ $rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class keyword host output mismatch, or status $rc)"; diff -u test/ext/expected_methods_kw "$tmp/out" || true; ok=0; };
    SPINEL_GC_STRESS=1 "$tmp/kwhost" > "$tmp/out" 2>&1; rc=$?;
    cmp -s "$tmp/out" test/ext/expected_methods_kw && [ $rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class keyword host output mismatch under GC stress, or status $rc)"; diff -u test/ext/expected_methods_kw "$tmp/out" || true; ok=0; };
  else echo "ext-test: FAIL (--ext-class keyword host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/methods_kind.rb -c --no-line-map --rbs test/ext/methods_kind_sig --ext-init Init_ext_methods_kind \
      --ext-class all -o "$tmp/k.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (--ext-class declared kind emission)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/methods_kind_host.c "$tmp/k.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/kindhost" 2>"$tmp/cc.err"; then
    for gc in 0 1; do
      SPINEL_GC_STRESS=$gc "$tmp/kindhost" > "$tmp/out" 2>&1; rc=$?;
      cmp -s "$tmp/out" test/ext/expected_methods_kind && [ $rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class declared kind host output mismatch, GC stress $gc, or status $rc)"; diff -u test/ext/expected_methods_kind "$tmp/out" || true; ok=0; };
    done;
  else echo "ext-test: FAIL (--ext-class declared kind host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/methods_rec.rb -c --no-line-map --ext-init Init_ext_methods_rec \
      --ext-class all -o "$tmp/k.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (--ext-class record emission)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/methods_rec_host.c "$tmp/k.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/rechost" 2>"$tmp/cc.err"; then
    "$tmp/rechost" > "$tmp/out" 2>&1; rc=$?;
    cmp -s "$tmp/out" test/ext/expected_methods_rec && [ $rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class record host output mismatch, or status $rc)"; diff -u test/ext/expected_methods_rec "$tmp/out" || true; ok=0; };
    SPINEL_GC_STRESS=1 "$tmp/rechost" > "$tmp/out" 2>&1; rc=$?;
    cmp -s "$tmp/out" test/ext/expected_methods_rec && [ $rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class record host output mismatch under GC stress, or status $rc)"; diff -u test/ext/expected_methods_rec "$tmp/out" || true; ok=0; };
  else echo "ext-test: FAIL (--ext-class record host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/freeze_guard.rb -c --no-line-map --ext-init Init_ext_freeze \
      --ext-entry ExtFreeze.both,ExtFreeze.hit,ExtFreeze.touch --ext-class ExtFreeze::In -o "$tmp/fz.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (--ext-class freeze emission)"; ok=0;
  else for k in In Out; do
    awk "/sp_${k}_bump\(sp_${k} \*self\) \{/,/^}/" "$tmp/fz.c" | grep -Fq sp_gc_is_frozen ||
      { echo "ext-test: FAIL (a store of $k does not ask the frozen bit a host can set)"; ok=0; };
  done; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/unreached_return.rb -c --no-line-map --ext-init Init_ext_unreached \
      --ext-entry ExtUnreached.mk,ExtUnreached.add,ExtUnreached.open_ids -o "$tmp/u.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (unreached_return emission)"; ok=0;
  elif ! awk '/^struct sp_Store_s \{/,/^\}/' "$tmp/u.c" | grep -Fq 'sp_PtrArray * iv_items;'; then
    echo "ext-test: FAIL (an --ext-entry whose value joins an Array of one class kept it boxed)"; ok=0;
  fi;
fi;
if [ $ok -eq 1 ]; then
  for t in int:ExtSPI:3:4 float:ExtSPF:0.75:0.25 bool:ExtSPB:1:0; do
    set -- $(echo "$t" | tr : ' '); f=$1; m=$2; a=$3; b=$4;
    if ! "$SPINEL" test/ext/scalar_param_$f.rb -c --no-line-map --ext-init Init_ext_scalar_param \
        --ext-entry $m.fit,$m.sum -o "$tmp/s.c" >/dev/null 2>&1; then
      echo "ext-test: FAIL (scalar_param_$f emission)"; ok=0;
    elif ! awk '/^struct sp_Holder_s \{/,/^\}/' "$tmp/s.c" | grep -Fq 'sp_Base * iv_model;'; then
      echo "ext-test: FAIL (an --ext-entry's $f parameter was seeded as any value and boxed @model)"; ok=0;
    elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" -DSP_LIB=$m -DSP_A=$a -DSP_B=$b test/ext/scalar_param_host.c "$tmp/s.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/shost" 2>"$tmp/cc.err"; then
      "$tmp/shost" > "$tmp/out" 2>&1; rc=$?;
      if [ $f = bool ]; then e='1 1\n0 2\n'; else e='1 1\n1 2\n'; fi;
      printf "$e" | cmp -s - "$tmp/out" && [ $rc -eq 0 ] ||
        { echo "ext-test: FAIL (scalar_param_$f host output mismatch, or status $rc)"; cat "$tmp/out"; ok=0; };
    else echo "ext-test: FAIL (scalar_param_$f host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
  done;
  if ! "$SPINEL" test/ext/const_recv_waits.rb -c --no-line-map --ext-init Init_ext_crw \
      --ext-entry ExtCRW.fit,ExtCRW.kind -o "$tmp/c.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (const_recv_waits emission)"; ok=0;
  elif ! awk '/^struct sp_Holder_s \{/,/^\}/' "$tmp/c.c" | grep -Fq 'sp_Base * iv_model;'; then
    echo "ext-test: FAIL (a call on a constant walked before its value took a builtin's answer and boxed @model)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/const_recv_waits_host.c "$tmp/c.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/chost" 2>"$tmp/cc.err"; then
    "$tmp/chost" > "$tmp/out" 2>&1; rc=$?;
    printf '1\n2\n' | cmp -s - "$tmp/out" && [ $rc -eq 0 ] ||
      { echo "ext-test: FAIL (const_recv_waits host output mismatch, or status $rc)"; cat "$tmp/out"; ok=0; };
  else echo "ext-test: FAIL (const_recv_waits host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/copy_hook.rb -c --no-line-map --ext-init Init_ext_copy \
      --ext-entry ExtCopy.basket,ExtCopy.crate,ExtCopy.tray --ext-class all -o "$tmp/cp.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (--ext-class copy hook emission)"; ok=0;
  elif ! grep -Fq 'SP_INSTALL_HOOK(sp_user_init_copy_hook' "$tmp/cp.c"; then
    echo "ext-test: FAIL (a host's dup would not run initialize_copy)"; ok=0;
  else for k in Basket Crate Tray; do
    awk '/^static void sp_user_init_copy_dispatch\(.*\{/,/^}/' "$tmp/cp.c" | grep -Eq "sp_${k}[A-Za-z_]*initialize_copy" ||
      { echo "ext-test: FAIL (the copy hook leaves out $k)"; ok=0; };
  done; fi;
  if ! "$SPINEL" test/ext/copy_hook_alias.rb -c --no-line-map --ext-init Init_ext_copya \
      --ext-entry ExtCopyAlias.tray --ext-class all -o "$tmp/cpa.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (--ext-class emission of an aliased copy hook)"; ok=0;
  elif ! grep -Eq 'case [0-9]+: sp_Tray_copy_from\(' "$tmp/cpa.c"; then
    echo "ext-test: FAIL (a host's dup would not run an aliased initialize_copy)"; ok=0;
  fi;
  if ! "$SPINEL" test/ext/copy_hook_object.rb -c --no-line-map --ext-init Init_ext_copyo \
      --ext-entry ExtCopyObject.bin --ext-class all -o "$tmp/cpo.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (--ext-class emission of a copy hook of Object)"; ok=0;
  elif ! grep -Fq 'SP_INSTALL_HOOK(sp_user_init_copy_hook' "$tmp/cpo.c"; then
    echo "ext-test: FAIL (a host's dup would not run the initialize_copy of Object)"; ok=0;
  elif ! $CC -O0 -w $PLATFORM_FLAGS -Ilib -I"$tmp" -c "$tmp/cpo.c" -o "$tmp/cpo.o" 2>"$tmp/cc.err"; then
    echo "ext-test: FAIL (the copy hook of Object did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0;
  fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/typed_untyped_new.rb -c --no-line-map --ext-init Init_ext_tu \
      --ext-entry ExtTU.shape,ExtTU.mk -o "$tmp/tu.c" >"$tmp/tu.out" 2>&1; then
    echo "ext-test: FAIL (a typed and an untyped --ext-entry that new one class did not compile)"; sed -n 1,3p "$tmp/tu.out"; ok=0;
  fi;
  for xc in ExtTC::Shape ExtTC::Maker ExtTC; do
    "$SPINEL" test/ext/typed_ext_class_new.rb -c --no-line-map --ext-init Init_ext_tc \
      --ext-entry ExtTC.shape --ext-class $xc -o "$tmp/tc.c" >"$tmp/tc.out" 2>&1 ||
      { echo "ext-test: FAIL (a typed --ext-entry and --ext-class $xc that new one class did not compile)"; sed -n 1,3p "$tmp/tc.out"; ok=0; };
  done;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/writers_kind.rb -c --no-line-map --ext-init Init_ext_writers \
      --ext-class all -o "$tmp/k.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (--ext-class writer emission)"; ok=0;
  elif $CC -O1 -w $PLATFORM_FLAGS -Ilib -I"$tmp" test/ext/writers_kind_host.c "$tmp/k.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/wkhost" 2>"$tmp/cc.err"; then
    for gc in 0 1; do
      if [ $gc = 1 ]; then SPINEL_GC_STRESS=1 "$tmp/wkhost" > "$tmp/out" 2>&1; rc=$?; else "$tmp/wkhost" > "$tmp/out" 2>&1; rc=$?; fi;
      cmp -s "$tmp/out" test/ext/expected_writers_kind && [ $rc -eq 0 ] || { echo "ext-test: FAIL (--ext-class writer host output mismatch, GC stress $gc, or status $rc)"; diff -u test/ext/expected_writers_kind "$tmp/out" || true; ok=0; };
    done;
  else echo "ext-test: FAIL (--ext-class writer host C did not compile)"; sed -n 1,6p "$tmp/cc.err"; ok=0; fi;
fi;
if [ $ok -eq 1 ]; then
  if ! "$SPINEL" test/ext/dup_leaf.rb -c --no-line-map --ext-init Init_ext_dup \
      --ext-entry ExtDup.go --ext-class ExtDupB::Base -o "$tmp/d.c" >/dev/null 2>&1; then
    echo "ext-test: FAIL (--ext-class path emission with two classes of one leaf name)"; ok=0;
  elif ! grep -Fq '"b")[1]), 0,' "$tmp/d.c" || grep -Fq '"a")[1]), 0,' "$tmp/d.c" || grep -Fq '"c")[1]), 0,' "$tmp/d.c"; then
    echo "ext-test: FAIL (--ext-class ExtDupB::Base exports a class other than ExtDupB::Base)"; ok=0;
  fi;
  if "$SPINEL" test/ext/dup_leaf.rb -c --no-line-map --ext-init Init_ext_dup \
      --ext-entry ExtDup.go --ext-class Base -o "$tmp/d.c" >"$tmp/d.out" 2>&1; then
    echo "ext-test: FAIL (--ext-class Base named two classes and compiled)"; ok=0;
  else grep -q "names 2 classes" "$tmp/d.out" || { echo "ext-test: FAIL (--ext-class Base refused without naming both classes)"; sed -n 1,3p "$tmp/d.out"; ok=0; }; fi;
  for xc in ExtDupTop ::ExtDupTop; do
    if ! "$SPINEL" test/ext/dup_leaf.rb -c --no-line-map --ext-init Init_ext_dup \
        --ext-entry ExtDup.go,ExtDup.top --ext-class $xc -o "$tmp/d.c" >/dev/null 2>&1; then
      echo "ext-test: FAIL (--ext-class $xc emission)"; ok=0;
    elif ! grep -Fq '"d")[1]), 0,' "$tmp/d.c" || ! grep -Fq '"d")[1]), 1,' "$tmp/d.c" || ! grep -Fq '"new")[1]), 1,' "$tmp/d.c"; then
      echo "ext-test: FAIL (--ext-class $xc has no row of an optional parameter or of new)"; ok=0;
    fi;
  done;
fi;
if [ $ok -eq 1 ]; then
  awk 'BEGIN { print "module W"; for (i = 1; i <= 120; i++) printf "  def self.entry_with_a_long_name_%04d(x) = x + %d\n", i, i; print "end" }' > "$tmp/w.rb";
  wl=$(awk 'BEGIN { for (i = 1; i <= 120; i++) printf "%sW.entry_with_a_long_name_%04d", (i > 1 ? "," : ""), i }');
  if ! "$SPINEL" "$tmp/w.rb" -c --no-line-map --ext-init Init_ext_wide --ext-entry "$wl" -o "$tmp/w.c" >"$tmp/w.out" 2>&1; then
    echo "ext-test: FAIL (an --ext-entry list past 2048 bytes did not compile)"; sed -n 1,3p "$tmp/w.out"; ok=0;
  elif [ $(grep -c 'sp_W_s_entry_with_a_long_name_[0-9]*(' "$tmp/w.h") -ne 120 ]; then
    echo "ext-test: FAIL (an --ext-entry list past 2048 bytes exported $(grep -c 'sp_W_s_entry_with_a_long_name_[0-9]*(' "$tmp/w.h") of its 120 methods)"; ok=0;
  fi;
fi;
rm -rf "$tmp";
if [ $ok -eq 1 ]; then echo "ext-test: pass"; else exit 1; fi
