# A blockless each on an endless Range of the program's objects walks by
# succ as it is read (first, take, next, a lazy chain), typed or held in a
# value that may be nil; a begin with no succ raises at the first pull.

class V
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def succ = V.new(@n + 1)
  def <=>(o) = @n <=> o.n
  def inspect = "V#{@n}"
end
e = (V.new(1)..)
p e.each.first(2)
p e.each.take(3)
p e.each.lazy.map { |x| x.n * 10 }.first(3)
p e.each.lazy.select { |x| x.n.even? }.first(2)
en = e.each
p en.next, en.next, en.peek
en.rewind
p en.next
p e.each.size
p e.each_entry.first(2)
p e.each.with_index.first(2)
p e.each.each_slice(2).first(2)
p e.each.find { |x| x.n > 4 }
p e.each.inspect
p (V.new(1)..V.new(3)).each.to_a
p (V.new(1)..V.new(3)).each.size
p (V.new(1)..V.new(3)).each.inspect
ee = e
ee = nil if ARGV.size > 99
p ee.each.first(2)
p ee.each.take(3)
p ee.each.lazy.map { |x| x.n }.first(4)
p ee.each.size
p ee.each_entry.first(1)
bb = (V.new(1)..V.new(2))
bb = nil if ARGV.size > 99
p bb.each.to_a, bb.each.size
class W
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = @n <=> o.n
end
w = (W.new(1)..).each
p w.class
begin; w.first(1); rescue TypeError => x; p x.message; end
