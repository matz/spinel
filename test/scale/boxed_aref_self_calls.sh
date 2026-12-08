#!/bin/sh
# N instance methods of a class a subclass inherits, each reading `row[i]`
# three times off the elements of an Array that may hold a Struct class, an
# Array or a class with its own `[]`, each read beside a call of a method of
# its own that the subclass overrides. The boxed `[]` (emit_boxed_class_aref)
# re-enters its call under the name `new` and puts the name back; the
# dispatch on self that follows asks whether the method runs only on the
# classes inheriting it (cplan_scope_runs_only_inherited), whose facts
# (self_only_facts) walked every method's body again after each rename, so
# the methods' emission grew with the square of the program.
n=${1:-100}
cat <<'RUBY'
Rec = Struct.new(:a)
class Keyed
  def self.[](i) = i * 2
end
class Base
  def rows_of(i)
    rows = []
    rows << Rec if i > 5
    rows << [1, 2] if i > 3
    rows << Keyed if i > 7
    rows
  end
  def bump(t) = t + 1
RUBY
i=0
while [ "$i" -lt "$n" ]; do
  cat <<RUBY
  def m$i(i)
    t = 0
    rows_of(i).each do |row|
      t = bump(t) if row[0].to_s.size > $i
      t = bump(t) if row[1].to_s.size > $i
      t = bump(t) if row[2].to_s.size > $i
    end
    t
  end
RUBY
  i=$((i + 1))
done
cat <<'RUBY'
end
class Sub < Base
  def bump(t) = t + 2
end
s = 0
o = ARGV.empty? ? Base.new : Sub.new
RUBY
i=0
while [ "$i" -lt "$n" ]; do
  echo "s += o.m$i(ARGV.size)"
  i=$((i + 1))
done
echo 'p s'
