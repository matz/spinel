#!/bin/sh
# N classes that each write one instance variable name on the class itself and
# read it back, and N that do so on an instance. A pass that follows the
# variable by its bare name reads the N classes' writes for each reader, and
# one that binds `K.set(v)` to each class with a `set` asks N classes at each
# of N calls: both grow as N^2.
N=${1:-10}
awk -v N="$N" 'BEGIN {
  for (i = 0; i < N; i++) {
    printf "class C%d\n  def self.set(v) = @zed = v\n  def self.zed = @zed\nend\nC%d.set(%d)\np C%d.zed\n", i, i, i, i
    printf "class K%d\n  def initialize(z) = @zed = z\n  def zed = @zed\nend\np K%d.new(%d).zed\n", i, i, i
  }
}'
