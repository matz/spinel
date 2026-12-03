# A Bignum operand that can be nil (an ivar not yet set, an element past
# the end) compared with a Rational: == and === are false, != is true,
# <=> is nil, and < <= > >= raise as for nil. The NULL Bignum crashed.
class C
  def set = (@b = 2**70)
  def b = @b
end
o = C.new
r = Rational(1, 3)
a = [2**70, 2**71]
p o.b == r, r == o.b, o.b != r, r != o.b
p o.b === r, r === o.b
p (o.b <=> r), (r <=> o.b)
p a[5] == r, (a[5] <=> r)
case o.b
when r then p :hit
else p :miss
end
case r
when o.b then p :hit
else p :miss
end
[-> { o.b < r }, -> { o.b >= r }, -> { r < o.b }, -> { r >= o.b }].each do |f|
  f.call
rescue NoMethodError, ArgumentError => e
  p e.class, e.message
end
o.set
p o.b == r, r != o.b, (o.b <=> r), (r <=> o.b), o.b > r, r < o.b
