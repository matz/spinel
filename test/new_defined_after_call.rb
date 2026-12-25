# A class method `new` that a later opening defines: a call in a method body
# that runs before it builds an instance with the class's own constructor, and
# a method called on the result runs that class's method.
class Other
  def e = :other
end

class Bare
  attr_reader :v
  def initialize(v = 0) = @v = v
  def e = [1, @v]
  def self.f = new(4).e
  def self.g = new(5).v
  def self.h = [6, 7].map { |i| new(i).e }
end
class Under < Bare
  def e = [2, @v]
end
p Bare.f, Under.f, Bare.g, Under.g, Bare.h, Under.h
class Bare; def self.new(v = 9) = v == 4 ? Other.new : super; end
p Bare.f, Under.f, Bare.g, Under.g, Bare.h, Under.h
class Under; def self.new(*) = [:u, super]; end
p Bare.f, Under.new(3)[1].v, Under.new(4)[1].e

class Named
  def e = 1
end
def direct = Named.new.e
def through
  x = Named.new
  [x.e, x.class]
end
p direct, through
class Named; def self.new = Other.new; end
p direct, through

class Eigen
  def e = 1
  def self.f = new.e
end
p Eigen.f
class Eigen
  class << self
    def new = Other.new
  end
end
p Eigen.f

class Single
  def e = 1
  def self.f = new.e
end
p Single.f
Single.define_singleton_method(:new) { Other.new }
p Single.f

class Outside
  def e = 1
  def self.f = new.e
end
p Outside.f
def Outside.new = Other.new
p Outside.f

# The arguments of the early call reach the instance's variables.
class Holder
  def initialize(items, k: nil, &b)
    @items = items
    @k = k
    @b = b
  end
  def first = [@items[0].e, @k && @k.e, @b && @b.call(@items[0])]
  def self.make(*a, **k, &b) = new(*a, **k, &b)
  def self.one = new([Other.new], k: Other.new) { |i| [i.e] }
end
p Holder.make([Other.new], k: Other.new) { |i| i.e }.first, Holder.one.first
class Holder; def self.new(items, k: 0) = [items.length]; end
p Holder.make([Other.new]), Holder.one
