# A range is a Float range when EITHER endpoint is one, and its endpoint
# methods answer the endpoint the caller wrote (#3837).
p((-Float::INFINITY..5).max)
p((-Float::INFINITY..5).last)
p((1..5.0).min)
p((1.0..5.0).max)
p((1..5).max)
p((0.5..5).max)
p((1..5.5).min)

# ...also through a local or an instance variable holding the range
q = 0.5..3
p q.end, q.last, q.max, q.end + 1
r = 0.5..2.5
p r.end
class FloatRangeBox
  def initialize(r) = @r = r
  def ends = [@r.end, @r.last, @r.max]
end
p FloatRangeBox.new(0.5..3).ends
p FloatRangeBox.new(0.5..2.5).ends
p FloatRangeBox.new(-Float::INFINITY..5).ends
p FloatRangeBox.new(3.5..3).ends
def widen(r) = (0.5..r.end)
p widen(0.5..3), widen(0.5..2.5)
