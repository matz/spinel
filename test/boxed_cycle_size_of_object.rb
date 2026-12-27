# The size of a blockless cycle on a boxed object of a program's class is made of the object's own, asked when it is.
def b(x) = [x, 1][0]

class Sized
  include Enumerable
  attr_writer :n
  def initialize(n) = @n = n
  def each; yield 1; yield 2; end
  def size
    puts "size"
    @n
  end
end
s = Sized.new(2)
e = b(s).cycle
f = b(s).cycle(3)
s.n = 7
p e.size, f.size, f.to_a
[nil, 0, 2.5].each { |n| s.n = n; p e.size, f.size, b(s).cycle(-1).size }
s.n = 5
p f.with_index.size, f.each_entry.size, f.each_slice(2).size, f.each_cons(2).size, e.each_slice(2).size, f.cycle.size

class Unsized
  include Enumerable
  def each; yield 1; end
end
p b(Unsized.new).cycle.size, b(Unsized.new).cycle(2).size

class Attr
  include Enumerable
  attr_accessor :size
  def each; yield 1; end
end
a = Attr.new
p b(a).cycle.size
a.size = 4
p b(a).cycle.size, b(a).cycle(2).size

module Four
  def size = 4
end
class Mixed
  include Enumerable
  include Four
  def each; yield 1; end
end
class Below < Mixed
  def size = super + 1
end
class Hidden < Mixed
  private def size(x = 6) = x
end
[Mixed.new, Below.new, Hidden.new].each { |x| p b(x).cycle(2).size }

# a cycle of such a cycle is read as it is pulled too
class Three
  include Enumerable
  def each; yield 1; yield 2; end
  def size = 3
end
t = b(Three.new)
e = [t.cycle, 1][0]
p e.cycle(2).first(3), e.cycle(2).size, t.cycle(2).cycle.size
p t.cycle(2).with_index.first(3), t.cycle(2).each_slice(3).each_cons(2).size
