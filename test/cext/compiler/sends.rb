require_relative 'sends'

class Four
  def abcd = :abcd
  def axcd = :axcd
  def aycd(n) = [:aycd, n]
  def azcd(a, b = 0) = [:azcd, a, b]
  def a = :a
  def +(n) = "plus #{n}"
  def [](n) = "at #{n}"
  def total(*all) = all.sum
end
class Counts
  def total(*all) = all.size
end

o = Four.new
p CextSends.four(o)
p CextSends.computed(o, :abcd, []), CextSends.computed(o, :aycd, [3]), CextSends.computed(o, :azcd, [3, 4])
p CextSends.total(o, []), CextSends.total(o, [1, 2, 3]), CextSends.total(Counts.new, [1, 2, 3, 4])
p CextSends.applied(o, [4, 5]), CextSends.applied(Counts.new, [4, 5])
