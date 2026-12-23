#!/bin/sh
# N exception classes, each with a writer of one shared attribute and of one
# of its own, and a method per class that rescues several classes and writes,
# operator-writes and reads the attributes. Each such call asks which of the
# classes a write on a rescued value reaches (exc_writer_classes): kept per
# name, the classes and the program's call names are read once a name; asked
# of each class at each call, over the call names again, it grows as N^3.
N=${1:-10}
awk -v N="$N" 'BEGIN {
  for (i = 0; i < N; i++)
    printf "class E%d < StandardError\n  attr_accessor :code\n  attr_writer :w%d\nend\n", i, i
  for (i = 0; i < N; i++) {
    printf "def m%d\n  raise E%d\nrescue E%d, IOError => e\n", i, i, i
    printf "  e.code = %d\n  e.code += 1\n  e.w%d = e.code\n  e.code\nend\n", i, i
  }
  print "t = 0"
  for (i = 0; i < N; i++) printf "t += m%d\n", i
  print "p t"
}'
