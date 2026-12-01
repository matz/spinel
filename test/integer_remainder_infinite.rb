# Integer#remainder by an infinite Float of the other sign answers the
# receiver, as CRuby's num_remainder does; of the same sign, the Float.
p(-4.remainder(Float::INFINITY))
p(-4.remainder(-Float::INFINITY))
p 4.remainder(Float::INFINITY)
p 4.remainder(-Float::INFINITY)
p 0.remainder(Float::INFINITY)
p((2**70).remainder(-Float::INFINITY))
p(-7.remainder(3))
p 7.remainder(-2.5)
x = [Float::INFINITY, 3][0]
p(-4.remainder(x))
