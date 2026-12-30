# Array#fill with a handed-on block, on a value that may also be an object of a class with its own fill
class Bag
  def fill(*r, &b) = [:bag, r, b&.call(5, 6)]
end
def all(t, &b) = t.fill(&b)
def from(t, a, &b) = t.fill(a, &b)
def span(t, a, n, &b) = t.fill(a, n, &b)
def lit(t) = t.fill(1) { |i| i * 2 }
[Bag.new, [3, 4], ["a", "b"], [1.5, 2.5], [nil, :a], []].each do |t|
  n = 0
  p span(t, 0, 1) { |i| n += 1; i + 9 }
  p from(t, 1) { |i| i.to_s * 2 }
  p from(t, 1..3) { |i| i * 1.5 }
  p from(t, -1) { |i| [i, n] }
  p span(t, nil, 2) { |i| :s }
  p span(t, 4, 2) { |i| i }
  p span(t, 0, -1) { |i| i }
  p all(t) { |i| i * 3 }
  p lit(t)
  p from(t, "z"), span(t, 7, 1)
  p t unless Bag === t
end
def err(t, a, &b)
  t.fill(a, &b)
rescue TypeError, RangeError, FrozenError => e
  [e.class, e.message]
end
p err([1], "x") { 1 }, err([1], -5..2) { 1 }, err([1].freeze, 0) { 1 }
r = [1, 2, 3, 4, 5]
p from(r, 0) { |i| r.pop; i * 10 }
