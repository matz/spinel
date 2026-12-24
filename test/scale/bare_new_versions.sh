#!/bin/sh
# K classes that each define a method of one name, call it on a bare `new` in
# a class method, and define it again with a literal define_method in a later
# opening. The version entries ask each call of the class it stands in and of
# those below it; asked of each class that defines the name, K^3.
n=${1:-200}
i=0
while [ "$i" -lt "$n" ]; do
  echo "class S$i"
  echo "  def entry = $i"
  echo "  def self.first = new.entry"
  echo "end"
  echo "S$i.first"
  echo "class S$i"
  echo "  define_method(:entry) { $i + 1 }"
  echo "end"
  i=$((i + 1))
done
echo "p S0.first"
