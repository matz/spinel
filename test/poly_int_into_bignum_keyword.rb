# spinel: int64
# a keyword parameter that takes an Integer at one call and a Bignum at
# another, reached by a dispatch on a boxed value
class K
  def kw(a:) = a
  def two(a:, b: 2) = [a, b]
  def self.m(a:) = a
  attr_reader :v
  def initialize(v: 0) = @v = v
  def yl(a:) = yield(a)
end
class L < K; end
def pick(n) = n > 0 ? 5 : nil
o = [K.new, L.new, "s"][ARGV.size]
p o.kw(a: 1)
p o.kw(a: 2**70)
p o.two(a: 3), o.two(b: 4, a: 2**71), o.two(a: 1, b: 2**72), o.two(a: 2**70, b: 5)
p o.yl(a: 6) { |x| x + 1 }, o.yl(a: 2**70) { |x| x + 1 }
p o.kw(a: pick(1)), o.kw(a: pick(0))
h = {a: 9}
p o.kw(**h)
c = [K, L, 3][ARGV.size]
p c.m(a: 1), c.m(a: 2**70)
p c.new(v: 2**70).v, c.new(v: 5).v, c.new.v
