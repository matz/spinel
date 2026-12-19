# A class-level ivar written in a class body where the write's value is
# read (an assignment, a receiver, an argument) is the slot the class's
# singleton accessor reads.
class Foo
  class << self; attr_reader :a, :b, :c, :d, :e; end
  y = (@a = 9)
  (@b = 2).tap { }
  p(@c = 3)
  @e = (@d = 4) + 1
end
p Foo.a, Foo.b, Foo.c, Foo.d, Foo.e

module M
  class << self; attr_reader :x, :y; end
  z = (@x = "s")
  w = (@y ||= 1.5)
end
p M.x, M.y

class Bar
  class << self; attr_accessor :v; end
  [1].each { |q| @v = q }
  t = (@v = 7) if true
end
p Bar.v
