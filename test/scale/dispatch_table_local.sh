#!/bin/sh
# A dispatch table (`@fetch[i][a]` read as an Integer) set up unrolled: one
# local written N times, each write a Method, then N stores of it. Whether
# the table's rows are entries walks the local's writes from each store; a
# walk per store grows as N^2 (table_local_int_returning keeps each local's
# verdict for the table's check, a local that reads itself too). With "N plain" each store is the Method
# itself, with no local.
[ $# -eq 1 ] && set -- $1   # "N mode" as one argument too
N=${1:-100}; MODE=${2:-local}
awk -v N="$N" -v MODE="$MODE" 'BEGIN {
  print "class Mem"
  print "  def initialize = @fetch = [nil] * " N
  print "  def peek_io(a) = a * 100"
  print "  def map(k)"
  if (MODE == "plain") {
    for (i = 0; i < N; i++) print "    @fetch[" i "] = method(:peek_io) if k == " i
  } else {
    print "    e = k == 0 ? method(:peek_io) : [1, 2]"
    print "    e = e if k < 0"
    for (i = 0; i < N; i++) print "    e = method(:peek_io) if k == " i
    for (i = 0; i < N; i++) print "    @fetch[" i "] = e"
  }
  print "  end"
  print "  def fetch(a) = @fetch[a][a]"
  print "end"
  print "q = Mem.new"
  print "q.map(1)"
  print "p q.fetch(1)"
}'
