# A bare `super` that fills two or more defaults that allocate holds each
# value while the next one is made.
class Dog
  def name = "dog"
end
class Fox
  def name = "fox"
end

module Two
  def two(a, b = Dog.new, k: Fox.new) = [a, b.name, k.name]
end
class Splat
  include Two
  def two(*a) = super
end
class Plain
  include Two
  def two(a) = super
end

class Base
  attr_reader :v
  def initialize(a, b = "b" * 40, c = [a, a], d = {k: a}) = @v = [a, b, c, d]
  def keys(a, b: "x" * 30, c: "y" * 30) = [a, b, c]
end
class Sub < Base
  def initialize(*a) = super
  def keys(a) = super
end

p Splat.new.two(1), Plain.new.two(2)
p Sub.new(3).v
p Sub.new(4).keys(5)
