# Rational ** an Integer past 64 bits answers a Rational, as CRuby's does,
# where a power computed in floats would answer a Float.
def big
  2**64
end
p Rational(1, 1) ** big
p Rational(-1, 1) ** big
p Rational(-1, 1) ** (big + 1)
p Rational(1, 1) ** -big
