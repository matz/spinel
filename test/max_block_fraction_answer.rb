a = [3, 1, 2]
p a.max { |x, y| Rational(y - x, 7) }
p a.max { |x, y| (y - x) / 7.0 }
p a.min { |x, y| Rational(y - x, 7) }
