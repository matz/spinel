# A yielding method whose `&blk` a block of its body reads, where that block
# runs in place (Array#each spliced), splices at its calls: no call runs a
# proc form of it, so none is written (one was, its parameters boxed)
module Par
  def self.each_index(n, &blk)
    yield 0 if n < 2
    [1].each { blk.call(n) }
  end
end

class Walk
  def initialize(xs) = @xs = xs
  def each_twice(k, &blk)
    yield k if k < 0
    @xs.each { |x| blk.call(x * k) }
    @xs.size
  end
end

Par.each_index(3) { |i| p i }
Par.each_index(1) { |i| p i }
p Walk.new([1, 2]).each_twice(3) { |v| p v }
p Walk.new([4]).each_twice(-1) { |v| p v }
