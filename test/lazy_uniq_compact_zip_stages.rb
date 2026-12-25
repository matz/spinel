# uniq, compact and zip as stages of a lazy chain over a Range, an
# Enumerator or an object whose class includes Enumerable: fused into the
# call that forces the chain, so an endless source works too.
class Coll
  include Enumerable
  def initialize(*a) = @a = a
  def each
    return enum_for(:each) unless block_given?
    @a.each { |x| yield x }
    self
  end
end
p((1..3).lazy.zip([1]).to_a)
p((1..).lazy.zip(1..).first(2))
p((1..3).lazy.uniq.to_a)
p((1..3).lazy.compact.to_a)
p(Coll.new(1,1,2).lazy.uniq.to_a)
p(Coll.new(1,nil).lazy.compact.to_a)
p(Coll.new(1,2).lazy.zip([3]).to_a)
p((1..).lazy.map { |x| x * 2 }.uniq.first(2))
p([1,2].each.lazy.zip([3]).to_a)
p((1..3).lazy.uniq { |x| x % 2 }.to_a)
p((1..3).lazy.zip([1]).map { |a, b| a }.to_a)
p([1, 2, 3].lazy.zip([1]).to_a)
p([1, 1, nil].lazy.uniq.to_a)
p([1, nil].lazy.compact.to_a)
p([1, 2].lazy.map { |x| x }.zip([5]).to_a)
p((1..3).lazy.uniq.first)
p((1..).lazy.map { |x| x.even? ? nil : x }.compact.first(3))
p((1..3).lazy.zip([4, 5], 6..).to_a)
p((1..2).lazy.zip({a: 1}).to_a)
p(((1..3).lazy.zip(5).to_a rescue $!))
p((1..4).lazy.zip(1..).select { |a, b| a.odd? }.to_a)
p((1..4).lazy.uniq { |x| next 0 if x < 3; x }.to_a)
p(Coll.new([1, 2], [1, 2], [3, 4]).lazy.uniq.map { |a, b| b }.to_a)
p((1..3).lazy.compact.uniq.zip(%w[a b]).first(2))
p([nil, 1, nil].each.lazy.compact.to_a)
p((1..3).lazy.uniq.each_slice(2).to_a)
p((1..6).lazy.each_slice(2).zip(1..).to_a)
p((r = (1..3).lazy.uniq; r.to_a))
p((1..3).lazy.zip.to_a)
(1..3).lazy.uniq.each { |x| p x }
p(("a".."c").lazy.zip(1..).to_a)
begin; (1..3).lazy.uniq { |x| break 5 }.to_a; rescue LocalJumpError => e; p e.class; end
p((1..3).lazy.uniq.sum)
p((1..3).lazy.zip([1]).count)
p((1..3).lazy.uniq.include?(2))
