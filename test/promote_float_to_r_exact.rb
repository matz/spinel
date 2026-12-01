# Under --int-overflow=promote, Float#to_r is exact: a Bignum's Rational
# where a small Rational's terms do not fit, as CRuby answers.
p 1.0e-23.to_r
p 1.0e-5.to_r
p 0.1.to_r
p 1.5.to_r
x = [1.0e-23, 0.5][0]
p x.to_r
p((x.to_r * 2).class)
p 1.0e30.to_r
