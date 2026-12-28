#!/bin/sh
# $1 classes of an instance method and a class method each, their class objects asked a respond_to? of a name only
# the run knows, beside one class that extends a module.
n=$1
printf 'module Tool\n  def tool = 1\nend\nclass Held\n  extend Tool\nend\n'
i=0; while [ $i -lt $n ]; do printf 'class K%d\n  def m%d = %d\n  def self.c%d = %d\nend\n' $i $i $i $i $i; i=$((i+1)); done
printf 'ks = [Held'
i=0; while [ $i -lt $n ]; do printf ', K%d' $i; i=$((i+1)); done
printf ']\nnm = ARGV.empty? ? :c1 : :m1\np ks.count { |k| k.respond_to?(nm) }\np Held.tool\n'
