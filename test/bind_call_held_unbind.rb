class Paint
  def color(x) = [:paint, x]
  def tint(x) = [:tint, x]
end

class Brush < Paint
  def color(x) = [:brush, x]
end

obj = Brush.new
p obj.color(4)
p [obj.method(:color).unbind].first.bind_call(obj, "red")
bound = obj.method(:color)
bound = obj.method(:tint) if ARGV.empty?
u = [bound.unbind].first
p u.bind_call(obj, "blue")
p u.bind(obj).call("green")

base = [Brush.instance_method(:color).super_method].first
p base.bind_call(obj, "white")
begin
  u.bind_call(Object.new, "grey")
rescue TypeError => e
  p e.class
end

class Base
  def describe(x) = [:base, x]
  def captured = [method(:describe).unbind].first
end
class Child < Base
  def describe(x) = [:child, x]
end
c = Child.new
p c.describe(4)
p c.captured.bind_call(c, "override")

class Parent
  def pair(a = 4, b) = [a, b]
end
class Pair < Parent
  def pair(a = 1, b) = [a, b]
end
pair = Pair.new
base_pair = [pair.method(:pair).super_method.unbind].first
p base_pair.bind(pair).call("last")
class Message
  def compose(x) = x
  def captured = [method(:compose).unbind].first
end
class Prefix < Message
  def compose(a = 4, b) = [a, b]
end
msg = Prefix.new
p msg.captured.bind(msg).call("body")

# A sibling capture does not force its keyword Hash into the base method.
class Numbered
  def label(x) = x + 2
  def pick = [method(:label).unbind].first
end
class Labelled < Numbered
  def label(x:) = [:label, x]
end
item = Labelled.new
p item.pick.bind_call(item, x: "text")
