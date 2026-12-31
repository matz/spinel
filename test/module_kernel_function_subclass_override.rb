# A module's method that calls a Kernel function, where a subclass of the class that includes the module has a method of
# that name: the subclass's instances run it, the others Kernel's.
module Says
  def bare(x) = puts(x)
  def on_self(x) = self.puts(x)
  def fmt(x) = format("%d", x)
  def conv(x) = Integer(x)

  def each_one(list)
    list.each { |x| puts(x) }
  end

  def evaled(x) = instance_eval { puts(x) }

  def fails
    raise ArgumentError, "kernel's"
  rescue ArgumentError => e
    e.message
  end
end

module Wrapped
  include Says
  def wrapped(x) = puts("<#{x}>")
end

class Base
  include Wrapped
end

class Own < Base
  def puts(x) = p([:own, x])
  def format(*a) = a
  def Integer(x) = "own #{x}"
  def raise(*a) = "own raise #{a.size}"
end

class Below < Own
end

class Plain < Base
end

[Base, Own, Below, Plain].each do |k|
  o = k.new
  o.bare("bare")
  o.on_self("self")
  p o.fmt(3), o.conv("4")
  o.each_one(["one", "two"])
  o.evaled("evaled")
  o.wrapped("wrapped")
  p o.fails
end

# two classes that include it, each with a subclass of its own, and one that has the method itself
module Shows
  def show(x) = print(x, "\n")
end

class A
  include Shows
end

class B
  prepend Shows
end

class HasOwn
  include Shows
  def print(*a) = p([:has_own, *a])
end

class A1 < A
  def print(*a) = p([:a1, *a])
end

class B1 < B
  def say(*a) = p([:b1, *a])
  alias print say
end

[A, B, HasOwn, A1, B1].each { |k| k.new.show(k.name) }

# extended: the class's own singleton methods, and a subclass's
class Ext
  extend Shows
end

class Ext1 < Ext
  def self.print(*a) = p([:ext1, *a])
end

Ext.show("ext")
Ext1.show("ext1")
