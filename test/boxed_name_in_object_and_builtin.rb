# A name the program defines in Object and in a builtin class: a value of another class that has the name built in
# keeps the builtin's, on a receiver that may be of several classes.
class Object
  def upcase = "object"
  def abs = -1
  def to_h = { object: 1 }
end
class String
  def upcase = "string"
end
class Integer
  def abs = "integer"
end
class Array
  def to_h = { array: 1 }
end
module Kernel
  def begin = "kernel"
end
class Hash
  def begin = "hash"
end
class Plain; end
class Own
  def upcase = "own"
end

p [+"q", :a, 1, nil, [1], Plain.new, Own.new].map { |v| v.upcase }
p [-1, -1.5, 3r, "s", :b].map { |v| v.abs }
p [[1], { a: 2 }, nil, 7].map { |v| v.to_h }
p [(1..2), { a: 1 }, "s"].map { |v| v.begin }
p [+"q", :a, 1].map(&:upcase)
def up(v) = v.upcase
p up("a"), up(:b), up(1)

# (one whose own def Object's method holds)
class Rational
  def numerator = 9
end
class Object
  def numerator = 4
end
p [3r, :a].map { |v| v.numerator }
