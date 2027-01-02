# spinel: share
# A module without `==` mixed into Object or top level (such as `include Math`)
# must not drop nil checks on typed variables of classes with their own `==`.

include Math

module Helpers
  def hlp = 1
end

class Object
  include Helpers
end

class Node
  attr_reader :val, :nxt
  def initialize(val, nxt) = (@val = val; @nxt = nxt)
  def ==(o) = o.is_a?(Node) && o.val == val
end

n = Node.new(1, Node.new(2, Node.new(3, nil)))
s = 0
while n != nil
  s += n.val
  n = n.nxt
end
p s

class V
  attr_reader :a
  def initialize(a) = @a = a
  def ==(o) = o.is_a?(V) && a == o.a
end

def f(x) = [x == nil, x != nil, x == V.new(1)]
def g(x) = [x === nil, nil != x]
puts f([V.new(1)].find { |v| v.a == 7 }).join(" ")
puts g([V.new(1)].find { |v| v.a == 7 }).join(" ")
p f(V.new(1)), g(V.new(1))

class E < StandardError
  attr_reader :code
  def initialize(m, code) = (super(m); @code = code)
  def ==(o) = o.is_a?(E) && o.code == code
end

last = nil
3.times do |i|
  begin
    raise E.new("x", i / 2)
  rescue E => e
    puts(last == nil ? "first" : last == e ? "again" : "new")
    last = e
  end
end
