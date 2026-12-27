# A <=> which gives a Bignum, a Float or a Rational orders by its sign.
class C
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = o.is_a?(C) ? (v - o.v) * $k : nil
  def succ = C.new(v + 1)
  def to_s = "C#{v}"
end
def t
  yield
rescue => e
  "#{e.class}: #{e.message}"
end
a, b, m = C.new(3), C.new(1), C.new(2)
[10**30, 2.5, Rational(1, 3)].each do |k|
  $k = k
  p t { [a < b, a > b, a <= b, a >= b, a == b, a == a] }
  p t { [m.between?(b, a), m.clamp(b, a).v, a.clamp(b, m).v, a.clamp(b..m).v] }
  p t { [[a, b, m].sort.map(&:v), [a, b, m].min.v, [a, b, m].max.v, [a, b, m].minmax.map(&:v)] }
  p t { [[a, b, m].sort { |x, y| x <=> y }.map(&:v), [a, b, m].max { |x, y| x <=> y }.v, [a, b, m].min(2).map(&:v)] }
  p t { [[a, b, m].sort_by { |x| x }.map(&:v), [a, b, m].max_by { |x| x }.v] }
  p t { r = (b..a); [r.cover?(m), r.include?(m), r === m, r.cover?(b..m), r.min.v, r.max.v, r.to_a.map(&:v)] }
  p t { r = (a..b); [r.cover?(m), r.min, r.max, r.to_a, r.count] }
  p t { [(b..a).step(1).map(&:v), (b..a).each_slice(2).count] }
  p t { [[b, a].max.v, [[a, 1], [b, 2]].sort.map(&:last)] }
  p t { (b...a).map(&:v) }
end
$k = "x"
p t { a < b }
p t { a == b }
p t { [a, b].sort }
