# zip with a block and no argument: an Array's gives the block [x], any other Enumerable's x itself
class Pairs
  include Enumerable
  def each
    yield 1
    yield 2, 3
    self
  end
end
class Row < Array; end
Point = Struct.new(:x, :y)
def pick(*a) = a[ARGV.size]

p((1..2).zip { |x| p x })
p(("a".."b").zip { |x| p x })
p([1, 2].each.zip { |*r| p r })
p([7, 8].each_with_index.zip { |x, i| p [x, i] })
p({ a: 1 }.zip { |x| p x })
p({ a: 1 }.zip { |k, v| p [k, v] })
p(Pairs.new.zip { |x| p x })
p(Point.new(1, 2).zip { |x| p x })
p([1, 2].zip { |x| p x })
p(Row.new([1, 2]).zip { |x| p x })

# the block's break and next, and an endless receiver
p((1..).zip { |x| break x * 10 if x > 2 })
p((1..3).zip { |x| next if x == 2; p x })
p([4, 5].each.zip { break })

# a receiver known only at run time
[pick(1..2, nil), pick([1, 2], nil), pick({ a: 1 }, nil), pick([1, 2].each, nil), pick(Pairs.new, nil)].each do |v|
  p(v.zip { |x| p x })
end
begin
  pick(5, nil).zip { |x| p x }
rescue NoMethodError => e
  puts e.message
end

# neither an is_a? nor an each of the receiver's own is asked
class Liar < Pairs
  def is_a?(c) = false
end
class Loud < Array
  def each = raise("not called")
end
[pick(Liar.new, nil), pick(Loud.new([1, 2]), nil)].each { |v| p(v.zip { |x| p x }) }

# recv&.zip { }
def made(v) = (puts "made"; v)
hash = pick({ a: 1 }, nil)
none = pick(nil, 1)
enum = ARGV.empty? ? [4, 5].each : nil
h = ARGV.empty? ? { a: 1 } : nil
p(hash&.zip { |x| p x }, h&.zip { |x| p x }, none&.zip { |x| p x }, enum&.zip { |x| p x })
p(pick([1, 2], nil)&.zip { |x| p x })
p(made(1..3)&.zip { |x| break x * 10 if x == 2 })

# an Array is read as the block runs
live = pick([1, 2], nil)
live.zip { |x| p x; live[1] = 9 }
live&.zip { |x| p x; live[1] = 8 }
grown = pick([1], nil)
grown.zip { |x| p x; grown << 5 if grown.size < 3 }
turns = [1, 2]
[turns, 5..6].each { |v| v.zip { |x| p x; turns[1] = 9 } }
