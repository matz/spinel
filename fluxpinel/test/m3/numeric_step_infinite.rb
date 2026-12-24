# Numeric#step where the start, the limit or the step is infinite or NaN.
I = Float::INFINITY
def t; r = yield; p r; rescue => e; p e; end
def s(a, *b, **k) = (o = []; a.step(*b, **k) { |x| o << x; break if o.size > 3 }; o)
[I, -I, 1, 1.0, 0.0].each { |a| [I, -I, 3, 3.5].each { |b| [1, -1, 1.0, I, -I, 0.5].each { |st| print [a, b, st].inspect, " "; t { s(a, b, st) } } } }
t { s(-I, by: 2) }
t { 1.step(I, 2).first(2) }
t { 1.0.step(-I, -2).first(2) }
t { 1.0.step(2.0, I).to_a }
t { (1.0..I).step(2).first(2) }
t { (-I..I).step(2) { |x| p x; break } }
t { (1..I).step(I) { |x| p x; } }
t { s(Float::NAN, 3) }
t { s(1, Float::NAN) }
t { s(1.0, 3, Float::NAN) }

# a Bignum steps to an infinity as Floats
inf = Float::INFINITY
p((10**30).step(inf, 2) { |x| break x }, (-(10**30)).step(-inf, -2) { |x| break x })
p 1.step(inf, 2) { |x| break x }, 5.step(-inf, -3) { |x| break x }, 1.step(inf, 2**70) { |x| break x }
