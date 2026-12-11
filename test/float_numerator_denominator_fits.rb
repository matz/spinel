# spinel: int64
# Float#numerator and #denominator answer a part that fits even where the
# other part does not: a whole Float's denominator is 1, a fraction's
# numerator its odd mantissa
p 1e300.denominator
p((2.0**70).denominator)
p((-1e-20).numerator)
p 1e-30.numerator
p [1e-20, :a][0].numerator
p [1e300, :a][0].denominator
p 0.1.numerator
p 0.75.denominator
