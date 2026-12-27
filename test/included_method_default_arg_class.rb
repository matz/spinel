# A module's method with a default argument, called through a class that includes, extends or prepends the module: the
# object the default makes is one the method's result may hold, whichever class calls it.
class Cat; def say = "cat"; end
class Dog; def say = "dog"; end
class Owl; def say = "owl"; end
class Elk; def say = "elk"; end
class Fox; def say = "fox"; end
class Hen; def say = "hen"; end
module Pair
  def two(a, b = Dog.new) = [a, b]
  def named(a, b: Owl.new) = [a, b]
  def same(a, b = a, c = Elk.new) = [b, c]
  def last(a, b = Fox.new, *r, z) = [a, b, z]
  def held(a, b = @pet) = [a, b]
  def made(a, b = other) = [a, b]
  def by(a, b = (a.say == "cat" ? Hen.new : Dog.new)) = [a, b]
  def keep(a, b = Dog.new) = @kept = [a, b]
  def kept = @kept
end
class User
  include Pair
  def initialize = @pet = Hen.new
  def other = Fox.new
  def all(x) = two(x)
end
class Kid < User
  def two(a, b = Elk.new) = super
  def bare(a) = method(:two).super_method.call(a)
end
class Front
  prepend Pair
  def two(a) = [a]
end
class Side; extend Pair; end
module Deep; include Pair; end
class Far; include Deep; end
u = User.new
p u.two(Cat.new).map(&:say), u.all(Cat.new).map(&:say), u.two(Cat.new, Owl.new).map(&:say)
p u.named(Cat.new).map(&:say), u.named(Cat.new, b: Hen.new).map(&:say), u.same(Cat.new).map(&:say), u.last(Cat.new, Owl.new).map(&:say)
p u.held(Cat.new).map(&:say), u.made(Cat.new).map(&:say), u.by(Cat.new).map(&:say), u.by(Owl.new).map(&:say)
u.keep(Cat.new)
p u.kept.map(&:say)
p Kid.new.two(Cat.new).map(&:say), Kid.new.bare(Cat.new).map(&:say), Front.new.two(Cat.new).map(&:say)
p Side.two(Cat.new).map(&:say), Side.named(Cat.new).map(&:say), Far.new.two(Cat.new).map(&:say), Far.new.same(Owl.new).map(&:say)

module Tool
  module_function
  def pick(x) = x
  def set(a, b = Dog.new, k: Owl.new) = [a, b, k]
end
class Hand
  include Tool
  def all(x) = set(x)
end
p Tool.pick(Cat.new).say, Hand.new.all(Cat.new).map(&:say), Tool.set(Cat.new).map(&:say)
