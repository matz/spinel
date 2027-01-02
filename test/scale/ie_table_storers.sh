#!/bin/sh
# A class that keeps blocks in a table (`def self.body(name, &block) =
# bodies[name] = block`) and runs one with instance_exec, and N methods that
# each fill a local Array and a local Hash of their own (`t << x`,
# `h[:k] = x`). The instance_exec's stored blocks are traced through every
# storing call of the program, and each storing call's receiver to the one
# write of its local: a trace that read every local write of the program for
# each receiver grows as N^2.
N=${1:-10}
awk -v N="$N" 'BEGIN {
  print "class Base"
  print "  def self.bodies = (@bodies ||= {})"
  print "  def self.body(name, &block) = bodies[name] = block"
  print "  def run(name) = instance_exec(&self.class.bodies[name])"
  print "end"
  print "class App < Base"
  print "  body(:one) { 1 }"
  print "end"
  print "p App.new.run(:one)"
  for (i = 0; i < N; i++) {
    printf "def m%d(x)\n  t%d = []\n  t%d << x\n  h%d = {}\n  h%d[:k] = x\n  t%d.size + h%d.size\nend\np m%d(%d)\n", i, i, i, i, i, i, i, i, i
  }
}'
