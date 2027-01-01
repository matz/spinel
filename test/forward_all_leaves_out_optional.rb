# `def m(...)` handing its arguments to a method whose parameters may be left
# out: a call that leaves one out gets the default, not a zero.
module Labelled
  def label(n = 7) = [:label, n]
end
class Base
  extend Labelled
  attr_reader :n
  def initialize(n = 4, *r)
    @n = [n, r]
    yield n if block_given?
  end
  def self.build(...) = new(...)
  def self.one(n = 4) = [n]
  def self.each_one(n = 4) = yield(n)
  def self.rest(a, *r) = [a, r]
  def self.keys(a = 1, k: 2, **o) = [a, k, o]
  def self.none = :none
  def go(n = 4) = yield(n)
  def rest(a, b = a + 1, *r) = yield(a, b, r)
  def maybe(n = 4)
    return [:none, n] unless block_given?
    yield n
  end
end

# instance methods, the parent yielding
class Child < Base
  def initialize(...) = super
  def go(...) = super
  def rest(...) = super(...)
  def maybe(...) = super
end
class Grandchild < Child
  def maybe(...) = super
end
p Child.new.go { |x| x }, Child.new.go(1) { |x| x }
p Child.new.rest(1) { |*a| a }, Child.new.rest(1, 5, 6, 7) { |*a| a }
p Child.new.maybe, Child.new.maybe(2), Grandchild.new.maybe { |x| x * 2 }
p Grandchild.new.maybe(nil) { |x| x.inspect }, Grandchild.new.maybe
p [1, 2].map { |q| Child.new.go { |x| break q } }
begin
  Child.new.rest { }
rescue ArgumentError => e
  puts e.message
end

# a yielding initialize
p Child.new.n, Child.new(2, "a") { |x| p x }.n
p Base.build { |x| p x }.n, Base.build(2, "a", 3).n

# class methods
class Sub < Base
  extend Labelled
  def self.build(...) = super
  def self.one(...) = super
  def self.each_one(...) = super
  def self.rest(...) = super(...)
  def self.label(...) = super
  class << self
    def keys(...) = super
    def none(...) = super
  end
end
p Sub.one, Sub.one(1), Sub.each_one { |x| x }, Sub.each_one(2) { |x| x }
p Sub.rest(1), Sub.rest(1, 2, "c"), Sub.label, Sub.label(1)
p Sub.keys, Sub.keys(3, k: 4, z: 5), Sub.none
p Sub.build(5) { |x| p x }.n, Sub.build(5, 6).n
begin
  Sub.none(1)
rescue ArgumentError => e
  puts e.message
end

class Maker < Base
  class << self
    def new(...) = super
  end
end
p Maker.new.n, Maker.new(1, 2).n

# a superclass of the same name in a module
module Outer
  class Same
    def self.go(n = 4) = [:outer, n]
  end
end
class Same < Outer::Same
  def self.go(...) = super
end
p Same.go, Same.go(1)

# an anonymous module, a Class.new body, and an object's own methods
class Front
  prepend(Module.new { def go(...) = super })
  prepend(Module.new { def far(...) = super(...) })
  def go(n = 5) = yield(n)
  def far(n = 6, *r) = yield(n, r)
end
p Front.new.go { |x| x }, Front.new.go(2) { |x| x }
p Front.new.far { |*a| a }, Front.new.far(1, 2) { |*a| a }
Made = Class.new(Base) do
  def go(...) = super
end
p Made.new.go { |x| x }, Made.new.go(1) { |x| x }
o = Base.new
def o.go(...) = super
class << o
  def maybe(...) = super
end
p o.go { |x| x }, o.go(1) { |x| x }, o.maybe, o.maybe(2) { |x| x + 1 }
