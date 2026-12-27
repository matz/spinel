# A subclass of Range inherits the Range#each the program defines later: an
# Enumerator made from its value in a box walks that each, and keeps the
# Range's size and inspect.
def y(v) = yield(v)
y("emi") { |v| v } if ARGV.size > 99
class R2 < Range; end
box = { a: R2.new(1, 3), k: (1..3), j: "emi" }
ms = [box[:a].map, box[:k].map, box[:a].each_slice(2)]
p ms.map(&:size), ms.map(&:inspect)
class Range
  def each
    yield 9
  end
end
p ms.map(&:to_a), ms.map(&:size), ms.map(&:inspect)
p box[:a].map { |x| x }
