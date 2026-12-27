# an end of an index Range: the Range is made first, and a Complex with an
# imaginary part compares with no number; an end that does converts by the
# program's to_int
class Complex
  def to_int = 2
end
class Rational
  def to_int = 1
end

def t
  p yield
rescue ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

ary = [5, 6, 7, 8]
mix = [5, "b", 7.0, 8]
[Complex(3, 1), Complex(3, 0), 7r / 2, 1, 1.5].each do |x|
  t { ary[0..x] }
  t { ary[0...x] }
  t { ary[x..3] }
  t { mix[0..x] }
  t { "abcdef"[0..x] }
  t { "abcdef"[x..4] }
  t { ary[..x] }
  t { ary[x..] }
  t { ary.first(x) }
end
