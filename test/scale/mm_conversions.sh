#!/bin/sh
# N classes, each made once and called through method_missing (mm) or a plain
# method (plain) that hands the call on with __send__, beside one Kernel#Float
# call. Each class with method_missing gets a helper for each conversion the
# bridge may ask of it (desugar_conv_method_missing): the row reads the work
# of N more such classes against N more plain ones, which stays linear in N
# whatever the helpers cost, so a ratio at 2x N could not see them.
n=${1:-10}
kind=${2:-mm}
awk -v n="$n" -v kind="$kind" 'BEGIN {
  for (i = 0; i < n; i++) {
    printf "class W%d\n  def initialize(t) = @t = t\n", i
    if (kind == "mm") {
      print "  def method_missing(name, *args, &blk) = @t.__send__(name, *args, &blk)"
      print "  def respond_to_missing?(name, priv = false) = @t.respond_to?(name, priv)"
    } else print "  def fwd(name, *args, &blk) = @t.__send__(name, *args, &blk)"
    print "end"
  }
  print "objs = ["
  for (i = 0; i < n; i++) printf "  W%d.new(%d),\n", i, i
  print "]"
  print "s = 0"
  printf "objs.each { |o| s += %s }\n", (kind == "mm" ? "o.succ" : "o.fwd(:succ)")
  print "p s"
  print "p Float(ARGV.size.to_s)"
}'
