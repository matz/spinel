# A value that is an Integer or nil, or a Float or nil, may be nil when it
# gets a send. nil has no method of a reopened Numeric, so the send of a nil
# value runs the top-level def.
def foo = :top

class Numeric
  def foo = self + 1
end

x = [1].find { |v| v > 3 }
p x.send(:foo)
p [5, 6].index(7).send(:foo)

class Box
  def go = @v.send(:foo)
  def set = @v = 1
end
p Box.new.go

def opt(h = nil) = h.send(:foo)
p opt

p 3.send(:foo)
p 2.5.send(:foo)
