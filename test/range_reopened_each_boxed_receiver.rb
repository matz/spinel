# A Range held in a boxed value walks the program's Range#each for the
# Enumerable methods that CRuby runs through each, and adds up Integer
# endpoints for a blockless sum, as a typed Range does.
def early(r)
  [r.any? { |x| x > 2 }, r.sum, r.first(2)]
end
p early({ k: (1..3), j: "emi" }[:k])

class Range
  def each
    yield 100
    yield 7
  end
end

def sums(r)
  [r.sum, r.sum(5), r.sum(0.5), r.sum { |x| x * 2 }]
end
[1..3, 1...3, (1..), 3..1, 1.0..3, "a".."c"].each do |r|
  p((sums(r) rescue $!.class))
end

v = { k: (1..3), j: "emi" }[:k]
p v.any? { |x| x > 50 }
p v.each_with_object([]) { |x, m| m << x }
p v.first(1), v.first(0), v.first
p v.map { |x| x + 1 }
p v.count, v.min
p v.chunk_while { |a, b| a == b + 1 }.to_a
p early(v)
