#!/bin/sh
# N calls of a function the program attaches under a name it computes, on
# the module that extends FFI::Library (`Dyn.abs(-1)`), or with "N bare"
# bare from a method of a class that includes it (`abs(-1)`):
# rewrite_ffi_dynamic_calls sends each through the attached-function table
# and adds nodes for it. Whether a class is such a module, asked again after
# each rewrite, walked the whole table once per call; the answers are found
# once for the pass.
[ $# -eq 1 ] && set -- $1   # "N mode" as one argument too
N=${1:-10}; MODE=${2:-receiver}
awk -v N="$N" -v MODE="$MODE" 'BEGIN {
  print "require \"ffi\"\nmodule Dyn\n  extend FFI::Library\n  ffi_lib FFI::Library::LIBC"
  print "  def self.bind = [:abs].each { |name| attach_function name, [:int], :int }\nend\nDyn.bind"
  bare = MODE == "bare"
  if (bare) print "class Use\n  include Dyn"
  print "def total\n  n = 0"
  for (i = 0; i < N; i++) print (bare ? "  n += abs(-1)" : "  n += Dyn.abs(-1)")
  print "  n\nend"
  print (bare ? "end\np Use.new.total" : "p total")
}'
