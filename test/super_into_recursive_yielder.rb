# A super whose target calls itself with its block: the target is a function
# taking the block as a proc.
class Base
  def m(n, &b)
    return m(n - 1, &b) if n > 0
    yield n
  end

  def self.c(n, &b)
    return c(n - 1, &b) if n > 0
    yield
  end
end

class Bare < Base
  def m(n, &b) = super
  def self.c(n, &b) = super
end

class Passing < Base
  def m(n, &b) = super(n, &b)
end

class NoParam < Base
  def m(n)
    r = super
    [r]
  end
end

p Bare.new.m(2) { |x| x + 3 }, Bare.new.m(1) { "s" }
p Passing.new.m(2) { |x| x }, Passing.new.m(1) { :q }
p NoParam.new.m(0) { 9 }
[Base.new, Bare.new, Passing.new].each { |o| p o.m(1) { |x| x } }
p Bare.c(2) { 3 }, Bare.c(1) { "s" }, Base.c(1) { nil }

module Walks
  def w(n, &b)
    return w(n - 1, &b) if n > 0
    yield n
  end
end

class Walker
  include Walks
end

class Child < Walker
  def w(n, &b) = super
end
p Child.new.w(2) { |x| x + 3 }, Child.new.w(1) { "s" }
[Walker.new, Child.new].each { |o| p o.w(1) { |x| x } }

# The class a class method runs on reaches its super's target, from a method
# spliced into its caller too.
class Leaf < Bare; end
class Named < Base
  def self.c(n, &b)
    r = super
    [name, r]
  end
end
class NamedLeaf < Named; end
p Leaf.c(2) { 1 }, Named.c(2) { 1 }, NamedLeaf.c(1) { "s" }
[Base, Bare, Leaf].each { |k| p k.c(1) { :v } }
