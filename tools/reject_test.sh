#!/bin/sh
# Rejection diagnostics test suite (`make reject-test`).

set -u

SPINEL="${SPINEL:-bin/spinel}"

TMPBASE="${TMPDIR:-/tmp}"
TMPBASE="${TMPBASE%/}"
tmp=$(mktemp -d "${TMPBASE}/spinel-reject.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT
trap 'rm -rf "$tmp"; trap - EXIT; exit 130' INT
trap 'rm -rf "$tmp"; trap - EXIT; exit 143' TERM
ok=1

# expect_reject [-F|-E] [-f <flags>] <file> <pattern> <compiled_msg> <why_msg>
expect_reject() {
  _gmode=-q _flags="-c --no-line-map"
  while [ $# -gt 0 ]; do
    case "$1" in
      -F) _gmode=-qF; shift ;;
      -E) _gmode=-qE; shift ;;
      -f) _flags=$2; shift 2 ;;
      *) break ;;
    esac
  done
  _file=$1 _pat=$2 _cmsg=$3 _wmsg=$4
  rm -f "$tmp/r.out.bin"
  # shellcheck disable=SC2086
  if "$SPINEL" "$_file" $_flags -o "$tmp/r.out.bin" >"$tmp/r.out" 2>&1; then
    echo "reject-test: FAIL ($_cmsg)"
    ok=0
  elif ! grep "$_gmode" -- "$_pat" "$tmp/r.out"; then
    echo "reject-test: FAIL ($_wmsg)"
    sed -n 1,5p "$tmp/r.out"
    ok=0
  fi
}

# expect_tagged_reject <tag> <compiled_suffix>
expect_tagged_reject() {
  _tag=$1 _csuf=$2
  for _t in $(grep -l "^# spinel: ${_tag}: " test/reject/*.rb); do
    _why=$(sed -n "s/^# spinel: ${_tag}: //p" "$_t")
    expect_reject -F "$_t" "$_why" "$_t $_csuf" "$_t refused without saying why"
  done
}

expect_reject test/reject/string_split_local_each_rescue_modifier_retry.rb \
  "unsupported retry (outside rescue)" \
  "string_split_local_each_rescue_modifier_retry compiled" \
  "string_split_local_each_rescue_modifier_retry rejected without saying why"

expect_reject -f "-c" test/reject/ffi_struct_header_path.rb \
  "relative C header" \
  "ffi_struct header path" \
  "ffi_struct header path"

expect_reject -f "" test/reject/ffi_struct_header_type.rb \
  "ffi_struct div_t.rem type mismatch" \
  "ffi_struct field mismatch" \
  "ffi_struct field mismatch"

expect_reject test/reject/nilable_integer_aset_in_masgn.rb \
  "unsupported multiple assignment index target non-array/hash" \
  "nilable_integer_aset_in_masgn compiled" \
  "nilable_integer_aset_in_masgn rejected without saying why"

expect_reject -E -f "" test/reject/ffi_source_undeclared_call.rb \
  "(undeclared function|implicit declaration of function) .lfind" \
  "an ffi_source call to an undeclared function built" \
  "an ffi_source call to an undeclared function refused without saying why"

expect_reject test/reject/ffi_lib_runtime_name.rb \
  "ffi_lib. expects a compile-time string" \
  "an ffi_lib name that does not fold compiled" \
  "an ffi_lib name that does not fold refused without saying why"

expect_reject test/reject/ffi_lib_runtime_candidate.rb \
  "ffi_lib. expects a compile-time string" \
  "an ffi_lib Array candidate that does not fold compiled" \
  "an ffi_lib Array candidate that does not fold refused without saying why"

"$SPINEL" test/ffi-lib/cwd_relative.rb -c --no-line-map -o "$tmp/fcr.c" >/dev/null 2>&1 || {
  echo "reject-test: FAIL (ffi-lib/cwd_relative: -c)"; ok=0
}
grep -Fq "/* SPINEL_LINK: $(pwd)/libspinel_cwd_probe.so */" "$tmp/fcr.c" || {
  echo "reject-test: FAIL (a one-argument File.expand_path in ffi_lib did not name the working directory)"
  grep 'SPINEL_LINK' "$tmp/fcr.c"
  ok=0
}

expect_reject test/reject/singleton_on_untraceable_recv.rb \
  "singleton method that needs a self, on a receiver that is not one user-class instance" \
  "a singleton def on an untraceable receiver compiled" \
  "rejected without saying why"

if "$SPINEL" test/reject/singleton_untraced_no_self.rb -c --no-line-map -o "$tmp/r.c" >"$tmp/r.out" 2>&1; then
  echo "reject-test: FAIL (a singleton def no call could reach compiled)"; ok=0
else
  n=$(grep -c "singleton method on a receiver spinel cannot trace to one" "$tmp/r.out")
  [ "$n" -eq 16 ] || { echo "reject-test: FAIL (refused $n of 16 untraced singleton defs)"; sed -n 1,9p "$tmp/r.out"; ok=0; }
fi

expect_reject test/reject/lastline_singleton_uncalled_method_write.rb \
  "singleton method on a receiver spinel cannot trace to one" \
  'a def $_.m beside an uncalled method'\''s $_ write compiled' \
  "rejected without saying why"

expect_reject test/reject/redo_unlabeled_iterator.rb \
  "redo in this block" \
  "a redo with no label for it compiled" \
  "a redo with no label rejected without saying why"

expect_reject test/reject/class_body_block_next.rb \
  "next in a block that is a class body" \
  "a next in a class body block compiled" \
  "a next in a class body block rejected without saying why"

for t in $(grep -l '^# spinel: reject-subclass-yield$' test/reject/*.rb); do
  expect_reject "$t" "defined only in subclasses" "$t compiled" "$t refused without saying why"
done

expect_reject test/reject/instance_exec_default_ivar_write.rb \
  "on a value with no instance variable layout" \
  "an ivar written in a block default on a value with no ivars compiled" \
  "an ivar written in a block default rejected without saying why"

for t in $(grep -l '^# spinel: reject-last-keyword$' test/reject/*.rb); do
  expect_reject "$t" "splatted Hash literal" \
    "a final splat carrying a String variable compiled: $t" \
    "a final splat rejected without saying why: $t"
done

expect_reject test/reject/toplevel_include_yield_ivar_target.rb \
  "as a multiple-assignment target" \
  "an included method assigning an ivar beside a call as multiple-assignment targets compiled" \
  "included ivar target rejected without saying why"

for t in $(grep -l '^# spinel: reject-super-value$' test/reject/*.rb); do
  expect_reject "$t" 'unsupported value of `super` in initialize' \
    "the value of super in initialize compiled: $t" \
    "the value of super in initialize rejected without saying why: $t"
done

expect_tagged_reject reject-unsupported "compiled: a construct the compiler refuses"

for t in $(grep -l '^# spinel: reject-send-super$' test/reject/*.rb); do
  expect_reject "$t" 'unsupported `super` in a program-defined `send`' \
    "super from a program-defined send into Object#send compiled: $t" \
    "super from a program-defined send rejected without saying why: $t"
done

expect_reject test/reject/forwarding_super_yielding_optional.rb \
  "the forwarded arguments cannot leave one out" \
  "super(...) into a yielding parent with an optional compiled" \
  "super(...) into a yielding parent rejected without saying why"

expect_reject test/reject/forwarding_builtin_uneven_calls.rb \
  "forwarded into a builtin method, from calls that do not all pass the same number" \
  "... into a builtin from calls of different arities compiled" \
  "... into a builtin rejected without saying why"

expect_tagged_reject reject-builtin-module "compiled: a builtin module reopened as a class"
expect_tagged_reject reject-builtin-class "compiled: a builtin class built in C was reopened"
expect_tagged_reject reject-compact-path "compiled: a compact path was placed under the wrong parent"

expect_reject test/reject/compact_class_internal_name_clash.rb \
  "takes the internal name X__Foo" \
  "test/reject/compact_class_internal_name_clash.rb compiled: two classes share an internal name" \
  "test/reject/compact_class_internal_name_clash.rb rejected without saying why"

for t in $(grep -l '^# spinel: reject-constant-kind$' test/reject/*.rb); do
  bn=$(basename "$t" .rb)
  expect_reject -E "$t" "is not a (class|module)" \
    "#4318: $bn compiled" \
    "#4318: $bn rejected without saying why"
done

expect_reject test/reject/const_get_runtime_name.rb \
  "const_get with a name known only at run time" \
  "a const_get with a run-time name on a class value compiled" \
  "a run-time const_get refused without saying why"

for t in test/reject/load_path_alias.rb test/reject/load_path_alias_from.rb; do
  expect_reject "$t" "names the runtime's own Array" \
    "$t: an alias between \$LOAD_PATH and the program's own global compiled" \
    "$t: an alias of \$LOAD_PATH refused without saying why"
done

for t in test/reject/macro_*.rb; do
  pat="unsupported send with a runtime method name|unsupported .*CallNode .(module_eval|class_eval|const_set).|(module_eval|class_eval) of a String is supported only|no class is seen to define it at compile time"
  grep -q '^# spinel: reject-define-method-name$' "$t" && pat="define_method with a non-literal name|define_method in a method body is supported only"
  expect_reject -E "$t" "$pat" \
    "$t: a macro over state or a name it cannot compute was expanded" \
    "$t: refused without saying why"
done

for t in test/reject/class_eval_static_*.rb; do
  expect_reject -E "$t" "unsupported .*CallNode .class_eval.|class_eval of a String is supported only" \
    "$t: a class_eval string that reads differently spliced was grafted" \
    "$t: refused without saying why"
done

expect_reject test/reject/def_delegators_splat.rb \
  "def_delegators with arguments other than a literal symbol list" \
  "a def_delegators the parser could not rewrite compiled" \
  "a def_delegators refused without saying why"

expect_reject test/reject/ffi_ptr_ruby_object.rb \
  "a Ruby object has no C address" \
  "a Ruby object passed to an ffi pointer slot compiled" \
  "an ffi pointer slot refused a Ruby object without saying why"

expect_reject test/reject/class_eval_on_class_in_method.rb \
  "methods are added to Class only by a top-level" \
  "a Class.class_eval inside a method compiled" \
  "a Class.class_eval inside a method refused without saying why"

expect_reject test/reject/class_reopen_reserved_name.rb \
  "Class__reopen is reserved" \
  "a program declaring Class__reopen compiled" \
  "a program declaring Class__reopen refused without saying why"

expect_reject test/reject/instance_exec_refusal_moved_scope.rb \
  "1 refusal," \
  "ObjectSpace in an instance_exec block compiled" \
  "a refusal in an instance_exec block left its method moved, and a later call was refused too"

expect_reject test/reject/method_of_builtin_module.rb \
  "ENV.method(:each) is not supported: a Method object of a builtin module" \
  "a Method of a builtin module function compiled" \
  "a Method of a builtin module function refused without saying why"

expect_reject test/reject/method_of_package_native_func.rb \
  "Hasher.method(:hexdigest) is not supported: a Method object of a package's native function" \
  "a Method of a package native_func compiled" \
  "a Method of a package native_func refused without saying why"

for spec in "native_slot:instance variable write to a receiver without a writable slot"; do
  t="test/reject/object_method_ivar_${spec%%:*}.rb"
  why=${spec#*:}
  expect_reject -F -f "-c" "$t" "unsupported $why" "$t compiled" "$t refused without saying why"
done

expect_reject test/reject/bare_const_unreachable_const_missing.rb \
  "a const_missing for the bare constant X is not supported here: the program defines it only as A::X" \
  "an unreachable bare constant compiled beside a const_missing that would take the miss" \
  "an unreachable bare constant refused without saying why"

for t in test/reject/systemcallerror_subclass_errno_const*.rb; do
  expect_reject "$t" "an Errno constant defined in a subclass of SystemCallError" \
    "$t: an Errno constant in a subclass of SystemCallError compiled" \
    "$t: refused without saying why"
done

for t in test/reject/object_receiver_include*.rb; do
  expect_reject "$t" "Object.include(...) is not supported by AOT compilation" \
    "$t: an include into Object through an explicit receiver compiled" \
    "$t: refused without saying why"
done

"$SPINEL" test/reject/dynamic_send_then_refusal.rb -c --no-line-map -o "$tmp/ds.c" >"$tmp/ds.out" 2>&1
st=$?
if [ "$st" -ne 1 ] || ! grep -q "1 refusal," "$tmp/ds.out"; then
  echo "reject-test: FAIL (a refusal after a dynamic send's probed arms did not report cleanly, exit $st)"
  sed -n 1,5p "$tmp/ds.out"
  ok=0
fi

expect_tagged_reject reject-syntax "compiled: CRuby rejects it as a SyntaxError"
expect_tagged_reject reject-encode "compiled: an encode argument the runtime does not read"
expect_tagged_reject reject-conversion "compiled: a value no conversion keeps went into its slot"
expect_tagged_reject reject-lazy "compiled: a lazy chain held outside a local has no value at run time"
expect_tagged_reject reject-subclass "compiled: a subclass of a builtin has none of its parent's methods"

expect_reject test/reject/setter_symbol_block_builtin.rb \
  "setter Symbol" \
  "a setter Symbol as a builtin's block compiled" \
  "a setter Symbol as a builtin's block refused without saying why"

expect_reject test/reject/io_popen.rb \
  "IO.popen is not supported" \
  "IO.popen compiled into a run-time NoMethodError" \
  "IO.popen refused without saying why"

expect_reject -F test/reject/unsupported_node_kind.rb \
  "FlipFlopNode at test/reject/unsupported_node_kind.rb:5:8" \
  "a flip-flop compiled" \
  "an unsupported node kind refused without naming it"

expect_tagged_reject reject-time-parse "compiled into a run-time NoMethodError"

if [ "$ok" -eq 1 ]; then echo "reject-test: pass"; else exit 1; fi
