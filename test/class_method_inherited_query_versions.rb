# The same method in a program that defines a method twice: the name joins
# those that method_defined? of a run-time name may ask about.
module Mx
  def pair(n) = [method_defined?(n), superclass]
end

class Twice
  def one = 1
end
p Twice.new.one
class Twice
  def one = 2
end
p Twice.new.one

class A
  extend Mx
  def base = 0
end
class B < A
end
p A.pair(:base), B.pair(:base), A.pair(:one), B.pair(:one)
