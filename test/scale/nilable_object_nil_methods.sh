#!/bin/sh
# N classes each writing its own typed object ivar in initialize and calling
# NilClass methods (`frozen?`) on both a typed object local and the typed
# object ivar reader, exercising desugar_nilable_object_nil_methods,
# nil_split_may_nil (local writes), nil_split_ivar_may_nil (ivar writes), and
# nil_split_param_handed_nil (`new` calls for initialize).
N=${1:-100}
awk -v N="$N" 'BEGIN {
  for (i = 0; i < N; i++) {
    printf "class Box%d; end\n", i
    printf "class Obj%d\n", i
    printf "  attr_reader :val%d\n", i
    printf "  def initialize(v); @val%d = v; end\n", i
    printf "end\n"
  }
  for (i = 0; i < N; i++) {
    printf "def check%d(x)\n", i
    printf "  o = Obj%d.new(x)\n", i
    printf "  [o.frozen?, o.val%d.frozen?]\n", i
    printf "end\n"
  }
  for (i = 0; i < N; i++) {
    printf "p check%d(Box%d.new)\n", i, i
  }
}'
