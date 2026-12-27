# spinel: int64
# each_slice's and each_cons's size is counted from their source's, asked when it is
e = Enumerator.new(5) { |y| 5.times { |i| y << i } }
p e.each_slice(2).size, e.each_cons(2).size, e.each_cons(9).size, e.each_slice(9).size
p e.each_slice(2).with_index.size, e.each_slice(2).each_slice(2).size, e.each_slice(2).to_a
e = Enumerator.new(-> { puts "size"; 7 }) { |y| y << 1 }
s = e.each_slice(2)
puts "made"
p s.size, e.each_cons(3).size
p Enumerator.new(Float::INFINITY) { |y| loop { y << 1 } }.each_slice(2).size
p Enumerator.new { |y| y << 1 }.each_slice(2).size, loop.each_slice(2).size

class W
  include Enumerable
  attr_writer :a
  def initialize(*a) = @a = a
  def each = @a.each { |x| yield x }
  def size = @a.size
end
w = W.new(1, 2, 3, 4, 5)
s = w.each_slice(2)
p s.size, w.each_cons(2).size, w.each_cons(9).size, w.each_slice(2).to_a, w.each_cons(4).first
w.a = [1, 2]
p s.size, s.to_a
p W.new.each_slice(2).size, W.new.each_cons(2).size
p w.to_enum.size, w.to_enum(:each).size
class Ten < W
  def size = 10
end
p Ten.new(1).each_slice(3).size, [w, Ten.new(1)].map { |x| x.each_cons(2).size }
x = [1, w][1]
p x.each_slice(1).size, x.each_cons(2).size, x.to_enum.size, x.each_slice(2).to_a

class Hidden
  include Enumerable
  def each = (yield 1; yield 2; yield 3)
  private def size = 3
end
p Hidden.new.each_slice(2).size
class None
  include Enumerable
  def each = (yield 1; yield 2; yield 3)
end
p None.new.each_slice(2).size, None.new.each_cons(2).to_a
class Unsized
  include Enumerable
  def each = yield(1)
  def size = nil
end
p Unsized.new.each_slice(2).size

# a size past the word, a Float one and a negative one
[2**80, 2**64 - 1, 2**63 - 1, 5.5, 1e30, -1, -3, 0, nil, Float::INFINITY].each do |z|
  e = Enumerator.new(z) { |y| y << 1 }
  p [e.each_slice(2).size, e.each_cons(2).size]
end
[5.5, -5.5, 1e30].each do |z|
  e = Enumerator.new(-> { z }) { |y| y << 1 }
  p [e.size, e.each_slice(2).size, e.each_cons(2).size]
end
p Enumerator.new(5.5) { |y| y << 1 }.size, Enumerator.new(-5.5) { |y| y << 1 }.size
begin
  Enumerator.new(-Float::INFINITY) { |y| y << 1 }
rescue FloatDomainError => e
  puts e.message
end
begin
  Enumerator.new(-> { Float::NAN }) { |y| y << 1 }.each_cons(2).size
rescue ArgumentError => e
  puts e.message
end
# a size Proc's Rational is counted, and map keeps what the Proc answered
half = Enumerator.new(-> { Rational(5, 2) }) { |y| y << 1 }
p half.each_slice(2).size, half.each_cons(2).size, half.each_cons(4).size, half.map.size
p Enumerator.new(-> { 2.5 }) { |y| y << 1 }.map.size
p Enumerator.new(Rational(5, 2)) { |y| y << 1 }.size, Enumerator.new(2.0**62) { |y| y << 1 }.size
p Enumerator.new(-(2.0**63)) { |y| y << 1 }.size
big = Enumerator.new(Rational(2**81 + 1, 2**80)) { }
p big.size, big.each_cons(1).size, big.each_slice(1).size
p Enumerator.new(-> { Rational(2**81 + 1, 2**80) }) { }.size
p Enumerator.new(-> { Rational(2**63 - 1, 1) }) { }.each_slice(2).size, Enumerator.new(-> { Rational(7, 2) }) { }.each_slice(3).size
half = Enumerator.new(-> { 2.5 }) { |y| y << 1 }
p half.map.size, half.map.with_index.size, half.with_index.size
nan = Enumerator.new(-> { Float::NAN }) { |y| y << 1 }
p nan.map.with_index.size.nan?
