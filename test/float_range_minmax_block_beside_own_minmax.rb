class Pair
  include Enumerable
  def each; yield 2; yield 1; end
  def minmax(&blk) = [:own, blk ? blk.call(1, 2) : nil]
end
def mm(r, &blk)
  r.minmax(&blk)
rescue TypeError => e
  e.message
end
[1.0..2.0, [3, 1, 2], 1..3, Pair.new].each do |r|
  p mm(r) { |a, b| b <=> a }
end
