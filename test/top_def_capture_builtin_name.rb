# A top-level method whose name a builtin class also defines: an object of
# the program's own class, whose chain has no method of the name, captures
# the top-level method, while a builtin value captures its own.

def size = [:top, self.class]
def length = [:len, self.class]

class Item; end
class Sub < Item; end
class Fa < Array; end
class Holder
  def initialize(o) = @o = o
  def grab = @o.method(:size)
end

it = Item.new
p it.method(:size).call
p Sub.new.method(:size).call
p it.method(:length).call
p [it.method(:length).call, Sub.new.method(:size).call]
p 5.method(:size).call
p "abc".method(:size).call
p [1, 2].method(:size).call
p Fa.new([1, 2, 3]).method(:size).call
p Holder.new(Item.new).grab.call
p it.method(:size).owner
p it.send(:size), it.send(:length)
p Fa.new([1, 2]).send(:size), Fa.new([4]).__send__(:size)
