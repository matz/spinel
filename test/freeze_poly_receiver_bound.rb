# A freeze on a value whose classes the analysis bounds reaches only those
# classes: a String-or-nil's freeze freezes no object of the program's. An
# object a boxed freeze does reach still raises FrozenError with its inspect,
# ivars in the order they were assigned.
class Point
  def initialize(x)
    @x = x
  end
  def tag(t)
    @t = t
    self
  end
  def move(y)
    @y = y
    self
  end
end

s = [nil, "name"][ARGV.size + 1]
p s.freeze.frozen?
v = [Point.new(1).move(2), "x"][ARGV.size]
v.freeze
begin
  v.tag(3)
rescue FrozenError => e
  puts e.message.sub(/0x\h+/, "0x")
end
q = Point.new(5).tag(6).move(7)
p q.instance_variables
r = Point.new(8).move(9).tag(10)
p r.instance_variables
p r.frozen?
