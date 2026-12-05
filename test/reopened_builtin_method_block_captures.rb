# A method with a block parameter in a reopened Array, Hash or Range,
# called with a block that reads a local of its caller, or with a Proc
# local as `&cmp`: the block is a Proc that captures the local.
class Array
  def max(&b) = [:own_max, b ? b.call(1, 2) : :noblk]
  def sort(&b) = [:own_sort, b ? :blk : :noblk]
  def pick(&b) = [:own_pick, b.call(first)]
end
class Hash
  def each_key(&b) = [:own_each_key, b.call(keys.first)]
end
class Range
  def tally_with(&b) = [:own_range, b.call(first)]
end

cmp = proc { |a, b| a <=> b }
p [3, 1].max(&cmp), [3, 1].sort(&cmp), [3, 1].max, [3, 1].sort

k = 5
p([3, 1].max { |a, b| k + a + b })
p([3, 1].pick { |a| a * k })
p({ a: 1 }.each_key { |key| [key, k] })
p((2..4).tally_with { |v| v + k })

def go(c)
  n = 10
  [[3, 1].max(&c), [3, 1].pick { |a| a + n }]
end
p go(cmp), go(proc { |a, b| b - a })

k = 6
p([3, 1].pick { |a| k += a })
p k
