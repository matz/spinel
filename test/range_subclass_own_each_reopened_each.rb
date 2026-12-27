# A subclass of Range with an #each of its own, beside the program's own
# Range#each: the Enumerable methods of a Range walk the Range's #each and
# the subclass's instances their own, and a Range a boxed value holds walks
# the program's #each under a block too.
class R3 < Range
  def each
    yield :r3
  end
end
class R2 < Range; end
m = (1..3).map
n = R3.new(1, 3).map
box = { k: (1..3), a: R2.new(1, 2), j: "emi" }
class Range
  def each
    yield 9
  end
end
p m.to_a, n.to_a, (1..2).to_a, (1..2).map { |x| x }, R3.new(1, 2).map { |x| x }
box[:k].each { |v| p v }
box[:a].each { |v| p v }
p box[:k].map { |v| v + 1 }, box[:a].to_a
(1..2).each { |v| p v }
