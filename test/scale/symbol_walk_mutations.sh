#!/bin/sh
# A Symbol walk (psb_collect) reaching many local reads, in a program with
# many calls that change a container (`q << i`): the value x's to_proc
# converts is written N times from y, and y N times from z, so the walk
# reads y and z N times each, and each read asks for the calls that change
# that local. Answering from a list of every such call of the program made
# the walk's work the reads times the calls.
n=${1:-3000}
echo 'q = []'
i=0
while [ $i -lt $n ]; do echo "q << $i"; i=$((i+1)); done
echo 'z = 1'
echo 'y = 2'
echo 'x = [:upcase, 1][ARGV.size]'
i=0
while [ $i -lt $n ]; do echo "y = z if ARGV.size > $i"; i=$((i+1)); done
i=0
while [ $i -lt $n ]; do echo "x = y if ARGV.size < $i"; i=$((i+1)); done
echo 'p(x.to_proc.call("a")) if x.is_a?(Symbol)'
echo 'p q.size'
