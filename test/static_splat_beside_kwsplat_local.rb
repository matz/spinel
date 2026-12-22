e = []
f = [4]
h = {}
g = {a: 1}
p 1.bit_length(*e, **h)
p [3, 1].sort(*e, **h)
p 10.gcd(*f, **h)
p 5.clamp(*[1, 3], **h)
p 2.5.floor(*e, **h)
p (-3).abs(*e, **h)
p "ab".upcase(*e, **h)
p [1].push(*f, **h)
p((1.bit_length(*e, **g) rescue [$!.class, $!.message]))
p((10.gcd(*f, **g) rescue [$!.class, $!.message]))
p [1].push(*f, **g)
def m(a, b = 2, **kw) = [a, b, kw]
p m(*f, **h), m(*f, **g), m(*[1, 2], **h)
