# A small immutable object printed by Object's to_s or inspect shows the
# same address on every call, and its identity stays the same.

class Point
  def initialize = @x = 1
  def text = to_s
  def self_text = self.to_s
  def look = inspect
  def deep_text(n) = n == 0 ? to_s : deep_text(n - 1)
  def deep_look(n) = n == 0 ? inspect : deep_look(n - 1)
  def self_look = self.inspect
end

class Named
  def initialize = @y = 2
  def to_s = "named"
end

class Looked
  def initialize = @z = 3
  def inspect = "looked"
end

pt = Point.new
a = pt.to_s
b = pt.to_s
puts a == b, pt.text == a, pt.self_text == a
puts pt.inspect == pt.inspect, pt.look == pt.inspect, pt.self_look == pt.look
puts pt.deep_text(3) == a, pt.deep_text(5) == pt.deep_text(1)
puts pt.deep_look(4) == pt.inspect
puts pt.inspect.start_with?(a.chomp(">") + " ")
other = Point.new
puts other.to_s == a, other.inspect == pt.inspect

class Mark
  def initialize = @m = 4
end

mk = Mark.new
m = mk.to_s
puts mk.to_s == m, mk.inspect.start_with?(m.chomp(">"))
puts mk.object_id == mk.object_id, mk.equal?(mk), mk.hash == mk.hash

nm = Named.new
puts nm.to_s

lk = Looked.new
p lk
puts lk.to_s == lk.to_s
