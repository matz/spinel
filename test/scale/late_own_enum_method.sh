#!/bin/sh
# N classes that walk one #each, a flat_map their parent defines after an
# object has been made, a class method of the same name, and one flat_map call
# on a receiver only the run knows: the call has an arm per class.
n=${1:-100}
echo "class Other; def self.flat_map(*a, &b) = [1]; end"
echo "class Sub"
echo "  include Enumerable"
echo "  def initialize(*a) = @a = a"
echo "  def each(&b) = @a.each(&b)"
echo "end"
i=0
while [ "$i" -lt "$n" ]; do
  echo "class S$i < Sub; def k$i = $i; end"
  i=$((i + 1))
done
echo "L = ["
i=0
while [ "$i" -lt "$n" ]; do
  echo "  S$i.new(1, 2),"
  i=$((i + 1))
done
echo "  [1, 2], 3, Other]"
echo "def go(e, s) = e.flat_map { |x| [x, s] }.slice(0...-1)"
echo "p go(L[0], 0)"
echo "class Sub; def flat_map(*a, &b) = [:own, 1]; end"
echo "p go(L[1], 0), go(L[-3], 0)"
