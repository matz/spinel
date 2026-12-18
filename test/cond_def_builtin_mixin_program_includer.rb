# A def under a run-time condition in a reopening of Comparable, beside an
# Object def of the name, answers on an object of a program class that
# includes Comparable once its branch ran, and Object's when it did not.
class Object; def dual3 = "obj"; end
module Comparable
  def dual3 = "cmp" if ARGV.size < 100
end
class Foo
  include Comparable
  def <=>(o) = 0
end
p Foo.new.dual3
module Comparable
  def dual4 = "cmp4" if ARGV.size > 100
end
class Object; def dual4 = "obj4"; end
p Foo.new.dual4
