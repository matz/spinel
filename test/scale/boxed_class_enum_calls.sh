#!/bin/sh
# N classes under one base whose class methods are named like Enumerable's
# (find, select, count), each overriding find; a lookup that can answer any
# of them as a Class value; and N methods calling select, find and count
# with a block on a value read off an Array that holds an Array, a Hash and
# one of those Class values. desugar_builtin_enum_calls splits each such
# call into a Module arm and the builtin's copy, and asked whether the
# receiver may hold such a Class value (poly_recv_cmethod_answers) between
# the rewrites: each rewrite adds nodes and moves the call's block, so the
# next ask built the receiver walk's indexes for the whole program again,
# N times a program of N. Compiled to C at N=80 and N=160: the pass's
# counted work grows little faster than N.
N=${1:-10}
awk -v N="$N" 'BEGIN {
  print "class Base"
  print "  def self.find(id) = new"
  print "  def self.select(*a) = [new]"
  print "  def self.count = 0"
  print "end"
  for (i = 0; i < N; i++) {
    printf "class Widget%d < Base\n", i
    print "  def self.find(id) = new"
    printf "  def value = %d\n", i
    print "end"
  }
  print "class Registry"
  print "  def self.lookup(name)"
  print "    case name"
  for (i = 0; i < N; i++) printf "    when \"Widget%d\" then Widget%d\n", i, i
  print "    end"
  print "  end"
  print "end"
  print "class Report"
  for (i = 0; i < N; i++) {
    printf "  def self.run%d(v)\n", i
    print "    w = v.select { |x| x }"
    print "    f = v.find { |x| x }"
    print "    [w, f, v.count { |x| x }]"
    print "  end"
  }
  print "end"
  print "VALS = [[1, 2], { a: 1 }, Registry.lookup(ARGV[0].to_s)]"
  for (i = 0; i < N; i++) printf "p Report.run%d(VALS[%d %% 2])[2]\n", i, i
}'
