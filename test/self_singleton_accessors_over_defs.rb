# The same statement in a module, under an exception and a Struct, beside a def or a method_missing of the name.
class Base
  def x = :base
end
module M
  def on
    class << self; attr_accessor :x; end
    @x = 7
    x
  end
end
class C < Base
  include M
end
c, d = C.new, C.new
p c.x, c.on, c.x, d.x, Base.new.x
class G < StandardError
  def x = :own
  def on
    class << self; attr_reader :x; end
    @x = 8
    x
  end
end
g, h = G.new("e"), G.new("f")
p g.x, g.on, g.x, h.x
class B < Struct.new(:z)
  def method_missing(n, *a) = [:mm, n]
  def respond_to_missing?(*) = true
  def on
    class << self; attr_reader :y; end
    @y = 6
    y
  end
end
i, j = B.new(1), B.new(2)
p i.y, i.on, i.y, j.y, i.other
class Top
  def x = :base
  def z=(v)
    @zz = v
  end
end
class Ex < StandardError
  def x = :own
  def on
    class << self; attr_accessor :x; end
    @x = 3
    self
  end
end
class Below < Ex
  def x = [:b, super]
end
b, c = Below.new("b"), Below.new("c")
p b.x, b.on.x, c.x, b.send(:x), [b, c].map(&:x), b.dup.x, b.respond_to?(:x)

module Mod
  def on
    class << self; attr_accessor :z; end
    @z = 5
    self.z = 6
    @z
  end
end
class Inc < Top
  include Mod
end
d = Inc.new
d.z = 1
p d.on, d.x
