# An unset Integer or Float attribute is nil where the reader is called with
# a splat, a keyword splat or `...` that holds nothing, or with a block.
class Engine
  attr_accessor :size, :rate, :width

  def via(*a) = width(*a)
  def via_self(*a) = self.rate(*a)
  def blocked = width { 1 }
end

# methods of the same names with a rest parameter keep the splat in the call
class Other
  def size(*r, **k) = 1
  def rate(*r, **k) = 1.5
  def width(*r, **k) = 2
end

Engine.new.size = 7
Engine.new.rate = 2.5
Engine.new.width = 4

def size(...) = Engine.new.size(...)
def rate(*a, **k) = Engine.new.rate(*a, **k)

p size, rate
p Other.new.size, Other.new.rate, Other.new.width

a = []
e = Engine.new
x = e.size(*a)
p x, x.nil?, [e.rate(*a)], e.size(**{}), e.via, e.via_self
p e.size { 2 }, e.rate(&nil), e.blocked

e.size = 3
e.rate = 0.5
e.width = 5
p e.size(*a), e.rate(*a), e.via, e.via_self, e.size { 2 }, e.blocked
