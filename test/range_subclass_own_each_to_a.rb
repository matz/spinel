# A Range subclass with an #each of its own: to_a, entries and first(n)
# walk that #each, typed or boxed; first with no count is still the begin.
class R3 < Range
  def each
    yield :r3
    yield :r4
  end
end
r = R3.new(1, 2)
p r.to_a, r.entries, r.first, r.first(1), r.map { |x| x }, r.sort
box = { r: R3.new(1, 2), j: "emi" }
b = box[:r]
p b.to_a, b.entries, b.first, b.first(1), b.map { |x| x }, b.select { true }, b.sort
p box[:j].to_s
plain = { k: (1..3), j: "emi" }
p plain[:k].to_a, plain[:k].first(2), plain[:k].map { |x| x * 2 }
