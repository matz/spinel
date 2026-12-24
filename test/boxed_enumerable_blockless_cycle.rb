# cycle with no block on a boxed object of a program's class that includes Enumerable.
class Box
  def initialize(v) = @v = v
  def v = @v
end
Box.new("emi") if ARGV.size > 99
class Nums
  include Enumerable
  def initialize(*xs) = @xs = xs
  def each = @xs.each { |x| yield x }
end
class Sub < Nums; end
class Endless
  include Enumerable
  def each; i = 0; loop { yield i += 1 }; end
end
class Plain
  def each; yield 1; end
end
def t; p yield; rescue NoMethodError => e; puts "#{e.class}: #{e.message}"; end
def go(x)
  t { x.cycle.first(5) }
  t { x.cycle.class }
  t { x.cycle.size }
  t { x.cycle(2).to_a }
  t { x.cycle(2).size }
  t { r = []; x.cycle(2) { |v| r << v }; r }
  t { r = []; x.cycle { |v| r << v; break if r.size > 4 }; r }
  t { x.cycle.next }
  t { x.cycle.take(3) }
  t { x.cycle.lazy.map { |v| v }.first(3) }
  t { x.cycle.with_index.first(3) }
end
go(Box.new(Nums.new(1, 2)).v)
go(Box.new(Sub.new(1, 2)).v)
go(Box.new([1, 2]).v)
t { Box.new("a").v.cycle }
t { Box.new(Nums.new).v.cycle.first(2) }
t { Box.new(Endless.new).v.cycle.first(3) }
t { Box.new(Plain.new).v.cycle }
t { Box.new(Struct.new(:a, :b).new(1, 2)).v.cycle.first(3) }

# a counted cycle runs #each only as far as it is read, too
class Told
  include Enumerable
  def each; puts "each"; yield 1; yield 2; end
end
t { Box.new(Endless.new).v.cycle(2).first(3) }
t { Box.new(Endless.new).v.cycle(2).lazy.map { |v| v * 2 }.first(2) }
t { Box.new(Endless.new).v.cycle(2).size }
def counted(x)
  t { x.cycle(3).first(5) }
  t { x.cycle(0).to_a }
  t { x.cycle(-1).to_a }
  t { x.cycle(1).to_a }
  e = x.cycle(2)
  t { [e.next, e.next, e.next, e.next] }
  t { begin; e.next; rescue StopIteration => s; [s.result]; end }
  t { [e.to_a, e.to_a] }
  t { x.cycle(2).with_index.to_a }
end
counted(Box.new(Told.new).v)
t { Box.new(Nums.new).v.cycle(3).to_a }
Pair = Struct.new(:a, :b)
t { x = Box.new(Pair.new(1, 2)).v; [x.cycle.size, x.cycle(3).size, x.cycle(0).size, x.cycle(2).to_a] }

# a class with a size of its own
class Sized
  include Enumerable
  def each; yield 1; yield 2; end
  def size = 2
end
t { Box.new(Sized.new).v.cycle.first(5) }
t { Box.new(Sized.new).v.cycle(2).to_a }
