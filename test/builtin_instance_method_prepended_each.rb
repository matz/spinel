# A prepended `each` that yields, called through a captured
# instance_method(:each) or method(:each) with a block that appends to a
# local array: the block reaches the prepended method, and the Method's
# owner is the module.
module Seven
  def each
    yield 7
    self
  end
end

class Array
  prepend Seven
end

out = []
um = Array.instance_method(:each)
p um.owner
um.bind_call([1, 2]) { |x| out << x }
p out
out = []
um.bind([3]).call { |x| out << x }
p out
out = []
m = [1, 2].method(:each)
m.call { |x| out << x }
p out
out = []
m.unbind.bind([4]).call { |x| out << x }
p out

class Box
  def each
    yield 1
    self
  end
  prepend Seven
end

out = []
bu = Box.instance_method(:each)
p bu.owner
p bu.inspect.sub(/ [^ ]*:\d+>\z/, ">")
bu.bind_call(Box.new) { |x| out << x }
p out
out = []
Box.new.method(:each).call { |x| out << x }
p out
out = []
Box.new.each { |x| out << x }
p out
