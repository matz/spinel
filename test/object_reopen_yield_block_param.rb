# A block an Object method yields `self` to, called on an instance of a
# user class, takes that instance: a store through the block's parameter
# runs the class's own `[]=`, or its method_missing.
class Object
  def tap2
    yield self
    self
  end
end

class Box
  def initialize(t); @t = t; end
  def []=(k, v); @t[k] = v; end
end

class Prox
  def initialize(t); @t = t; end
  def method_missing(n, *a, &b); @t.send(n, *a, &b); end
  def respond_to_missing?(*) = true
end

h = {a: 1}
Box.new(h).tap2 { |x| x[:b] = 2 }
p h
g = {a: 1}
Prox.new(g).tap2 { |x| x[:b] = "s" }
p g
p(Box.new(h).tap2 { |x| p x.class }.class)
