#!/bin/sh
# N classes, each with a class method that makes ten calls through other
# classes' constants, in a program that requires the ffi package and has a
# module extending FFI::Library: whether a name is such a module is asked
# for each class definition (desugar_ffi_library_functions) and for each
# call on a constant (rewrite_ffi_dynamic_calls). An answer that walked the
# whole table each time grew as N^2; the names found once for each state of
# the table answer every question (ffi_library_module). With "N plain" the
# same classes without the package and the module.
[ $# -eq 1 ] && set -- $1   # "N mode" as one argument too
N=${1:-10}; MODE=${2:-ffi}
awk -v N="$N" -v MODE="$MODE" 'BEGIN {
  if (MODE != "plain") print "require \"ffi\"\nmodule Clib\n  extend FFI::Library\nend"
  for (i = 0; i < N; i++) {
    printf "class K%d\n  def self.v = %d\n  def self.sum\n    t = 0\n", i, i
    for (k = 0; k < 10; k++) printf "    t += K%d.v\n", (i * 7 + k * 13) % N
    print "    t\n  end\nend"
  }
  printf "p K0.sum + K%d.sum\n", N - 1
}'
