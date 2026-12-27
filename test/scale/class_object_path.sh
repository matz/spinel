#!/bin/sh
# N calls of a name that only the class's own method_missing answers, beside
# N modules and N classes that have nothing to do with them. An instance
# method of another class has the name too, so each call asks whether a
# module on a class object's path hides it (mm_class_call_missing). #19424
# asked every module for its place on that path, a walk of every class,
# before asking whether the module has the name at all: N^3, and an
# application with 1500 classes did not finish compiling.
N=${1:-10}
awk -v N="$N" 'BEGIN {
  print  "class Hook"
  print  "  def self.method_missing(name, *args) = args.size"
  print  "  def self.respond_to_missing?(*) = true"
  print  "end"
  print  "class Other"
  print  "  def probe(x) = x"
  print  "end"
  print  "p Other.new.probe(1)"
  for (i = 0; i < N; i++) {
    printf "module M%d\n  def m%d(x) = x + %d\nend\n", i, i, i
    printf "class C%d\n  include M%d\n  def v = m%d(1)\nend\n", i, i, i
    printf "def site%d(x) = Hook.probe(x, %d)\n", i, i
    printf "p C%d.new.v + site%d(%d)\n", i, i, i
  }
}'
