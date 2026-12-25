# A program's Range subclass, held boxed beside other values, walked by
# Enumerable's methods where the program reopens Range#each: the
# subclass's instance runs the reopened each, as a Range does.
class Rr < Range; end
def read(r) = [r.map { |x| x + 1 }, r.select { |x| x > 0 }, r.include?(2), r.sort, r.min, r.first(2), r.each_slice(1).to_a, r.reduce(0) { |s, x| s + x }]
vals = [(1..3), [5, 6], nil, Rr.new(1, 4)]
class Range
  def each
    yield 7
    yield 1
    self
  end
end
vals.each do |v|
  next if v.nil?
  p read(v)
end
p (1..3).map { |x| x * 2 }
p [Rr.new(2, 3), 1].map { |v| v.is_a?(Range) ? v.to_a : v }
