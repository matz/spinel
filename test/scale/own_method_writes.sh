#!/bin/sh
# N methods of the program and N writes of one local, each the value of a
# call of one of them: whether a write's value is a wrapper's of
# write_nonblock asks if the program defines the called name with def
# alone (nb_name_def_only), which reads every alias and every call that may
# define a method. A walk of the program for them per write, or per name,
# grows as N^2.
N=${1:-10}
awk -v N="$N" 'BEGIN {
  print "class A"
  for (i = 0; i < N; i++) printf "  def m%d(k) = k.to_s\n", i
  print "  def run(k)"
  print "    e = k == 0 ? 1 : \"a\""
  for (i = 0; i < N; i++) printf "    e = m%d(k) if k == %d\n", i, i
  print "    p e"
  print "  end"
  print "end"
  print "A.new.run(1)"
}'
