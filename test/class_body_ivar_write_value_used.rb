# A class-level instance variable written in the class body where the
# write's value is used (`y = (@x = 9)`, `(@x = 9).tap { }`, `p(@x = 9)`)
# is the one the class's singleton attr_reader reads. The reader answered
# nil: only a write standing as a statement linked the two.

class Foo
  class << self; attr_reader :x, :z, :w, :v; end
  y = (@x = 9)
  (@z = 3).tap { }
  p(@w = 4)
  @v = (@u = 5)
  p y
end
p Foo.x
p Foo.z
p Foo.w
p Foo.v

class Bar
  def self.x = @x
  y = (@x = "s")
end
p Bar.x
