#!/bin/sh
# Class-body macro calls that leave a statement as written: N classes with a
# method whose block may be kept, and N calls of a macro that hands its class
# to a method, each of which may run any of those blocks.
N=${1:-10}
awk -v N="$N" 'BEGIN {
  print  "module Reg"
  print  "  @all = []"
  print  "  def self.add(n) = @all << n"
  print  "end"
  print  "module Macros"
  print  "  def attribute(name)"
  print  "    declare(name)"
  print  "    define_method(\"#{name}_#{sfx}\") { 1 }"
  print  "  end"
  print  "end"
  for (i = 0; i < N; i++) {
    printf "class K%d\n  attr_accessor :a%d\n  def initialize(x) = @a%d = x\n", i, i, i
    printf "  def m%d(y) = hold%d { |z| p z, y }\n  def hold%d(&b) = b.call(1)\nend\n", i, i, i
  }
  for (i = 0; i < N; i++) {
    if (i % 20 == 0) {
      if (i) print "end"
      printf "class B%d\n  extend Macros\n  @sfx = \"a\"\n  def self.sfx = @sfx\n", i / 20
      print  "  def self.declare(n) = (Reg.add(n) if n != :t0; nil)"
    }
    printf "  attribute :t%d\n", i % 20
  }
  print  "end"
  print  "p B0.instance_methods(false).size"
}'
