# Integer ** Float is CRuby's fix_pow: a zero base raised to NaN is 0.0
# (C's pow answers NaN), typed and boxed.
def id(x) = x
id(1); id("s")
a = 0
b = Float::NAN
p a ** b
p 0 ** Float::NAN
p id(0) ** id(Float::NAN)
p 1 ** b
p 2 ** b
p a ** 0.0
p a ** -1.0
p a ** 2.5
p 3 ** 0.5
p id(4) ** id(0.5)
