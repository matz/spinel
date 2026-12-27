# A bare `prepend` or `include` in an instance method is a call on the object:
# an Array's or a String's own prepend, or the class's own method, never a mixin.
class Stack < Array
  def push_front(x) = prepend(x)
  def on_self(x) = self.prepend(x)
  def all(*xs) = prepend(*xs)
  def in_block(xs) = xs.each { |x| prepend(x) }
end

class Deep < Stack
  def twice(x) = prepend(x, x)
end

class Text < String
  def before(x) = prepend(x)
end

module Front
  def front(x) = prepend(x)
end

class Listed < Array
  include Front
end

class Named
  def prepend(x) = [:own_prepend, x]
  def include(x) = [:own_include, x]
  def extend(x) = [:own_extend, x]
  def calls(x) = [prepend(x), include(x), extend(x)]
end

class Below < Named
  def more(x) = [prepend(x), include(x)]
end

class Plain
  def mix(x) = include(x)
end

s = Stack.new([9])
s.push_front(1)
s.on_self(2)
s.all(3, 4)
s.in_block([5, 6])
p s, s.class

d = Deep.new
d.twice(7)
d.push_front(8)
p d

t = Text.new("b")
t.before("a")
p t, t.class

l = Listed.new
l.front(1)
p l

p Named.new.calls(1), Below.new.more(2)

begin
  Plain.new.mix(Comparable)
rescue NoMethodError => e
  puts e.message
end
