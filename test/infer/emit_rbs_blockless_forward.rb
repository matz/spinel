# --emit-rbs gives a method that answers another value without a block (its
# own block handed to an iterator, or a block_given? branch) a return that
# holds both, so --rbs keeps the blockless call's Enumerator.
class C
  def initialize(a) = (@a = a)
  def map(&blk) = @a.map(&blk)
  def each(&) = @a.each(&)
  def twice
    block_given? ? @a.map { |x| yield x * 2 } : @a.map
  end
end
c = C.new([1, 2])
p c.map { |v| v * 3 }
p c.map.with_index.to_a
p c.each.to_a
p c.twice { |v| v + 1 }
p c.twice.class
def evens(a, &blk) = a.select(&blk)
p evens([1, 2]) { |v| v.even? }
p evens([1, 2]).class
