def none = []
def one = [1]
e = none
p 1.bit_length(*e)
p 255.bit_length(*none)
p (-8).bit_length(*e)
p (2**70).bit_length(*e)
def bl(a) = 1.bit_length(*a)
p bl([])
p((bl([2]) rescue [$!.class, $!.message]))
f = one
p((1.bit_length(*f) rescue [$!.class, $!.message]))
p 5.digits(*e)
p 10.gcd(*e, 4)
p 5.clamp(*e, 1, 3)
p 2.5.floor(*e)
