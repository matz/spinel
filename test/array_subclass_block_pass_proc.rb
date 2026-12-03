# An Array subclass instance takes a real proc as its Array does: forwarded
# from a method of the subclass to a receiverless iterator of its Array,
# handed on through a super that spreads its arguments, and on find_all
# and to_h, whose block forms the subclass did not reach.
class D1 < Array
  def mc(&blk) = map!(&blk)
  def ri(&blk) = rindex(&blk)
  def un(&blk) = uniq(&blk)
  def so(&blk) = sort(&blk)
  def mx(&blk) = max(&blk)
  def fa(&blk) = find_all(&blk)
  def th(&blk) = to_h(&blk)
  def lit = find_all { |x| x.odd? }
end

class S1 < Array
  def map!(*a, &blk) = super(*a, &blk)
  def select(*a, &blk) = [:s1, super(*a, &blk)]
end

d = D1.new([1, 2, 3, 2])
p d.mc(&proc { |x| x * 2 })
p d
p d.ri(&proc { |x| x == 4 })
p d.un(&proc { |x| x % 3 })
p d.so(&proc { |x, y| y <=> x })
p d.mx(&proc { |x, y| x <=> y })
p d.fa(&proc { |x| x > 3 })
p d.th(&proc { |x| [x, x * 10] })
p D1.new([5, 6, 7]).lit
p D1.new([5, 6]).find_all { |x| x.even? }
p D1.new([5, 6]).to_h { |x| [x, -x] }

s = S1.new([1, 2])
p s.map!(&proc { |x| x + 10 })
p s
p s.select(&proc { |x| x > 11 })
