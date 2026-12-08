# A builtin Enumerable call written in a method of a class below
# BasicObject that has a method_missing: the call is the builtin's, not a
# name the blank slate misses.
class Blank < BasicObject
  def method_missing(m, *a) = "missing #{m}"
  def plain(x) = x.minmax
  def blk(x, &b) = x.minmax(&b)
  def sent(x, m, &b) = x.__send__(m, &b)
  def tallied(x) = x.tally
  def parted(x) = x.partition { |v| v > 1 }
end
def pick(n) = n == 0 ? [3, 1, 2] : (1..4)
b = Blank.new
2.times do |i|
  x = pick(i)
  puts b.plain(x).inspect
  puts b.blk(x).inspect
  puts b.blk(x) { |p, q| q <=> p }.inspect
  puts b.sent(x, :minmax).inspect
  puts b.sent(x, :minmax) { |p, q| q <=> p }.inspect
  puts b.sent(x, :sort).inspect
  puts b.tallied(x).inspect
  puts b.parted(x).inspect
end
puts b.nope
