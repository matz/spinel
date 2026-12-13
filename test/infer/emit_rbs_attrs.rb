# --emit-rbs writes a class's attr_reader, attr_writer and attr_accessor
# names, typed by their ivars, so the RBS class answers `v` and `v=`; a name
# the class also defs is written once, as that def.
class Point
  attr_accessor :x
  attr_reader :y
  attr_writer :tag
  attr_reader :size
  def initialize(x, y)
    @x = x
    @y = y
    @tag = "p"
  end
  def size = 2
  def tag_s = @tag
end
pt = Point.new(1, 2.5)
pt.x = 3
pt.tag = "q"
p pt.x, pt.y, pt.size, pt.tag_s
