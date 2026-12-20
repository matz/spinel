e = []
o = [2]
def f(*a, **k) = [a, k]
def g(*a) = a
def h(a) = a
p f(*e, **nil), f(*o, **nil), f(*o, **{})
p g(*e, **nil), g(*o, **nil), g(*o, **{})
p h(*o, **nil), h(*o, **{})
p [1].push(*o, **nil)
p 1.bit_length(*e, **nil), 255.bit_length(*e, **{})
p [3, 1].sort(*e, **nil), [3, 1].sort(*e, **{})
p 7.abs(*e, **nil), "a".upcase(*e, **nil)
p 10.digits(*o, **nil), 10.gcd(*o, **{})
p 1.clamp(*[0, 3], **nil)
p 2.5.floor(*e, **nil)
p 1.send(:bit_length, *e, **nil)
p((1.bit_length(*o, **nil) rescue $!.message))
