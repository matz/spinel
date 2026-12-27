# Object#inspect lists ivars in the order they were assigned, also where it
# runs through a super in an inspect of the program's, a version dispatcher's
# else arm (an inspect a reopening defines later or under a condition), or an
# inspect called before the reopening that defines one.
class Pt
  def initialize(x) = (@x = x)
  def a(v) = (@a = v; self)
  def b(v) = (@b = v; self)
end
pt = Pt.new(1).b(2).a(3)
puts pt.inspect.sub(/0x\h+/, "0x")
class Pt
  def inspect = "#<Pt #{@x}>"
end
puts pt.inspect

class Wrap
  def initialize(x) = (@x = x)
  def a(v) = (@a = v; self)
  def b(v) = (@b = v; self)
  def inspect = "W" + super
end
puts Wrap.new(1).a(2).b(3).inspect.sub(/0x\h+/, "0x")
puts Wrap.new(4).b(5).a(6).inspect.sub(/0x\h+/, "0x")

class Cond
  def initialize(x) = (@x = x)
  def a(v) = (@a = v; self)
  def b(v) = (@b = v; self)
end
c = Cond.new(1).b(2).a(3)
if ENV["SPINEL_TEST_NO_SUCH_VARIABLE"]
  class Cond
    def inspect = "cond"
  end
end
puts c.inspect.sub(/0x\h+/, "0x")
