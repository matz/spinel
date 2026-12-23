# Enumerable#chain, Enumerator#+ and Enumerator::Chain
c = [1, 2].chain([3], 4..5)
p c.class, c.is_a?(Enumerator), c, c.size, c.to_a
p c.map { |x| x * 2 }, c.first, c.first(4), c.include?(3), c.sum, c.min, c.reduce(:+)
p c.each { |x| break x * 10 if x == 2 }, c.each { |x| x }.equal?(c)
p c.with_index.to_a, c.with_index(1).map { |x, i| x * i }, c.each_with_index.to_a
p c.each_slice(2).to_a
p c.rewind.equal?(c), c.dup.to_a, c.lazy.map { |x| x + 1 }.first(2)
begin
  c.next
rescue NoMethodError => e
  p e.message
end

# the front and the slices of an Array, as a chunk_while reads them
p [1].chain([1, 2]).chunk_while { |a, b| a == b }.to_a
p [[3, 4]].chain([[1, 2], [3, 4]].each_slice(1)).to_a

# a source is read at each call of each, and no further than the block goes
a = [1]
live = a.chain([5])
a << 2
p live.to_a, live.size
endless = [1].chain([2].cycle)
p endless.first(4), endless.size

# the receivers, and the sources with no size
class Each
  include Enumerable
  def each
    yield 1
    yield 2, 3
    self
  end
end
S = Struct.new(:a, :b)
p Each.new.chain([4]).to_a, Each.new.chain([4]).size, [0].chain(Each.new).to_a
got = []
Each.new.chain([9]).each { |*v| got << v }
p got
p({ a: 1 }.chain([2]).to_a, { a: 1 }.chain({ b: 2 }).to_h, { a: 1 }.chain({ b: 2 }).map { |k, v| [v, k] })
p S.new(1, 2).chain([3]).to_a, (1..3).step(2).chain([1]).to_a, ("a".."c").chain([1]).to_a
p [[], {}, [].each, 1..2, Each.new, 5].map { |r| r.respond_to?(:chain) }

p [1].each + [2], ([1].each + [2] + [3]).to_a, [].each.respond_to?(:+)
p Enumerator::Chain.new([1], [2]).to_a, Enumerator::Chain.new.to_a, [1].chain.to_a
p Enumerator::Chain.superclass, Enumerator::Chain.name, Class.new(Enumerator::Chain).new([1]).to_a
begin
  [1].chain(:x).to_a
rescue NoMethodError => e
  p e.message
end

# a chain of the program's own
class Own
  def chain(*args) = [:own, *args]
end
p Own.new.chain(1)
