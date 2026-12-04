# A Range reopen's own map, collect, each_with_index or cycle, called with
# no block on an Integer Range, runs with the Range as self: the call went
# through the member Array and answered its Enumerator (#<Enumerator:
# 1..3:map>). The block form, Enumerable's reopen and an Array receiver
# call what they did.
class Range
  def map(&b) = b ? [:mine_blk, b.call(first)] : [:mine, first]
  def collect = :mycollect
  def each_with_index = :myewi
  def cycle(n = nil) = [:mycycle, n]
end
module Enumerable
  def flat_map = :enum_flat
end
p (1..3).map, (1..3).map { |x| x * 2 }, (1..3).collect, (1..3).each_with_index, (1..3).cycle, (1..3).cycle(2)
r = (1..4)
p r.map, r.collect
p [1, 2].map.with_index { |x, i| x * i }, [1].collect
p (1..3).flat_map
p (1..3).select.to_a
