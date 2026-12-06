#!/bin/sh
# N methods, each reading `row[0]` off the elements of an Array that may
# hold a Struct class, an Array or a class with its own `[]`, and N
# constants of a long Integer literal each that grow the table. The boxed
# `[]` (emit_boxed_class_aref) re-enters its call under the name `new` and
# puts the name and its index_ctor back; the next boxed call after it asked
# whether the program names BasicObject (program_has_basic_object) and
# whether the Array's local is handed on (pivs_local_escapes) with a walk of
# the whole table each, as the table had changed, so the methods' emission
# grew with the square of the program.
n=${1:-100}
cat <<'RUBY'
Rec = Struct.new(:a)
class Keyed
  def self.[](i) = i * 2
end
def rows_of(i)
  rows = []
  rows << Rec if i > 5
  rows << [1, 2] if i > 3
  rows << Keyed if i > 7
  rows
end
s = 0
RUBY
lits=$(i=0; while [ "$i" -lt 300 ]; do printf '%s, ' "$i"; i=$((i + 1)); done)
i=0
while [ "$i" -lt "$n" ]; do
  cat <<RUBY
def m$i(i)
  t = 0
  rows = rows_of(i)
  rows.each do |row|
    t += 1 if row[0].to_s.size > $i
  end
  t
end
s += m$i(ARGV.size)
F$i = [${lits}0]
RUBY
  i=$((i + 1))
done
echo 'p s'
