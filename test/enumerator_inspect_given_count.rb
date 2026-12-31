# A blockless each_slice(n), each_cons(n) or cycle(n) inspects with n as it was
# given, though the walk takes it as an Integer; a String Range's cycle(n) is
# over the Range, so an endless one has it too.
a = [3, 1, 2]
h = { a: 1 }
r = 1..3
b = [a, h, r][ARGV.size]
n = [2.7, 2, nil][ARGV.size]
m = [2, 2.7][ARGV.size]
f = 1.5
p a.each_slice(2.7), r.each_slice(2.7), h.each_slice(2.7), b.each_slice(2.7), ("a".."c").each_slice(2.7)
p a.each_cons(2.7), r.each_cons(2.7), b.each_cons(2.7), a.each.each_slice(1.5)
p a.cycle(1.5), r.cycle(1.5), a.cycle(f), a.cycle(nil), a.cycle(2), h.cycle(f)
p a.each_slice(n), a.each_slice(m), a.cycle(n), a.each_cons(n), b.each_slice(n)
p a.each_slice(2.7).to_a, a.each_slice(n).size, a.cycle(f).to_a, a.cycle(f).size, a.each_cons(n).to_a
p a.each_slice(2.7).with_index, a.each_slice(2.7).map { |x| x.sum }
e = a.each_slice(2.7)
p e.dup, e.next, e, e.each_slice(1.2)
begin
  a.each_slice(0.5)
rescue ArgumentError => x
  p x.message
end
begin
  a.each_slice(Float::NAN)
rescue RangeError => x
  p x.class, x.message
end
s = "a".."c"
p s.cycle(2), s.cycle, s.cycle(1.5), s.cycle(2).to_a, s.cycle(2).size, s.each_slice(2.7), s.each_cons(2)
v = [s, 1][ARGV.size]
p v.cycle(2), v.cycle, v.cycle(1.5)
p ("a"..).cycle(2), (1..3).cycle(2)
n = [2, nil, 2.5][ARGV.size]
p s.cycle(n), s.cycle(nil), s.cycle(nil).first(4), ("a"..).cycle(3).first(2), ("a"..).cycle(2).size
p s.cycle(2).with_index.to_a.last, s.cycle(0).to_a, s.cycle(-1).to_a, s.cycle(2).next
out = []
s.cycle(2) { |x| out << x }
p out, ("a"..."c").cycle(1).to_a

# a String Range's rounds are pulled one member at a time, and end with nil
e = ("a".."b").cycle(1)
p e.next, e.next
begin
  e.next
rescue StopIteration => x
  p x.result
end
p ("a".."c").cycle(1_000_000_000).first(4), ("a".."c").cycle(1_000_000_000).size
def cycled(x, n) = x.cycle(n)
p cycled(("a".."c"), 1_000_000_000).first(4), cycled([1, 2], 1.5)

# the receiver runs before the count is read
class Counted
  def receiver
    @n = 2.7
    [1, 2, 3]
  end
  def slices = (@n = 1.5; receiver.each_slice(@n))
  def windows = (@n = 1.5; receiver.each_cons(@n).to_a)
end
p Counted.new.slices, Counted.new.slices.to_a, Counted.new.windows
