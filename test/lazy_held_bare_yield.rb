# spinel: int64
# A yield of no value through a held Lazy's stages, a separator key of chunk, and the size of a concatenation.
class Key
  def ==(_) = true
end
def ch(l, &b) = l.chunk(&b)
p ch([1, 2, 3].lazy) { |x| x == 2 ? :_separator : Key.new }.map { |_, xs| xs }.to_a

class Bare
  include Enumerable
  def each
    yield
    yield 1
    yield 2, 3
    yield nil
  end
end
def src = Bare.new.lazy
def show(n, l)
  puts n
  l.each { |*a| p a }
end
show("none", src)
show("each_entry", src.each_entry)
show("cycle", src.cycle(2))
show("+", src + [4])
show("+ right", [4].lazy + Bare.new)
show("select", src.select { |x| true })
show("compact", src.compact)
show("take", src.take(2))
show("map", src.map { |*a| a })
show("with_index", src.with_index)
show("each_with_object", src.each_with_object(0))
show("zip", src.zip([1]))
show("flat_map", src.flat_map { |*a| [a] })
show("reverse_each", src.reverse_each.lazy)
show("each_slice", src.each_slice(2))
puts "block each_entry"
src.each_entry { |*a| p a }
p src.to_a, src.next_values
e = src.each_entry
p e.next_values, e.next_values, e.next_values, e.next_values

class Sized
  def initialize(n) = @n = n
  def each = yield(1)
  def size = @n
end
[2, 1.5, "bad", false, nil, Float::INFINITY, -Float::INFINITY, 2**70].each do |n|
  p(([1].lazy + Sized.new(n)).size)
rescue => e
  puts "#{e.class}: #{e.message}"
end
class Two
  include Enumerable
  def each = yield(1, 2)
end
def memo = Two.new.lazy.each_with_object(:m)
p memo.next_values, memo.map { |x, y| [y, x] }.to_a, memo.to_a
show("each_with_object, select", memo.select { |x| true })
