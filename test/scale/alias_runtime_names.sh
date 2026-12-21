#!/bin/sh
# $1 defs in one class. With "run" as $2 that class also makes literal aliases
# of half of them and has an alias_method whose new name is known only at run
# time, and a quarter as many further classes each have one of their own.
n=$1
printf 'class A\n  def o = 0\n'
i=0; while [ $i -lt $n ]; do printf '  def m%d = %d\n' $i $i; i=$((i+1)); done
if [ "$2" = run ]; then
  i=0; while [ $i -lt $((n/2)) ]; do printf '  alias_method :a%d, :m%d\n' $i $i; i=$((i+1)); done
  printf '  nm = [:m0].first\n  alias_method nm, :o\n'
fi
printf 'end\n'
if [ "$2" = run ]; then
  i=0; while [ $i -lt $((n/4)) ]; do printf 'class K%d\n  def o = 0\n  def m = 1\n  nm = [:m].first\n  alias_method nm, :o\nend\n' $i; i=$((i+1)); done
fi
printf 'a = A.new\n'
i=0; while [ $i -lt $n ]; do printf 'a.m%d\n' $i; i=$((i+1)); done
printf 'p a.o\n'
