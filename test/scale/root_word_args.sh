#!/bin/sh
# Each equal? can either raise or return. Its nested argument should be
# emitted once and shared between both arms.
awk -v n="${1:-6}" 'BEGIN {
  print "class Object; private :equal?; end"
  print "class FalseClass; public :equal?; end"
  print "def compare(flag)"
  expr = "true"
  for (i = 0; i < n; i++) expr = "flag.equal?(" expr ")"
  print "  " expr
  print "rescue NoMethodError => e"
  print "  [e.name, e.receiver, e.args]"
  print "end"
  print "p compare(true), compare(false)"
}'
