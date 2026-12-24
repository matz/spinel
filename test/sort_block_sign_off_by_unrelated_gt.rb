# spinel: int64
class Vec; def >(o) = true; end
p [3, 1, 2].max { |x, y| Rational(y - x, 7) }
p [3, 1, 2].min { |x, y| (y - x) * 0.5 }
p [3, 1, 2].sort { |x, y| (y - x) * 0.5 }
p [0.3, 0.1, 0.2].sort { |x, y| (y - x) }
p %w[bb a ccc].max { |x, y| (x.size - y.size) / 2.0 }
p [3, 1, 2].sort { |x, y| next 0.5 if x == y; (y - x) * 0.5 }
p [1,2,3].sort { |x, y| 2**70 * (y <=> x) }
p [3, 1, 2].sort { |x, y| Rational(y - x, 7) }
