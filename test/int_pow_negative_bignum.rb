# spinel: int64
# An Integer raised to a Bignum exponent: a base of 1 or -1 is an Integer,
# 0 to a negative exponent is ZeroDivisionError, and another base is
# "exponent is too large".

def show
  p yield
rescue => e
  p [e.class, e.message]
end

big = 2**70
[1, -1, 0, 2, -2].each do |n|
  x = [n, :a].first
  show { x ** -big }
  show { x ** -(big + 1) }
  show { x ** big }
  show { x ** (big + 1) }
  show { x ** -9223372036854775809 }
  show { x.pow(-9223372036854775809) }
end

show { (-1) ** -9223372036854775809 }
show { 1 ** -9223372036854775809 }
show { (-1).pow(-9223372036854775809) }
show { 1.pow(-9223372036854775809) }
show { 2.pow(-9223372036854775809) }
show { 1 ** -big }
show { (-1) ** -(big + 1) }
show { 0 ** -big }
show { 2 ** big }
show { big ** big }
show { 1.pow(-big) }
show { (-1).pow(big + 1) }
show { 2.pow(-big) }
show { 3 ** (big - big + 4) }
show { [big, :a].first ** big }
show { [big, :a].first ** -big }
show { [-1, :a].first ** (big * big) }
show { [2, :a].first ** -(2**63) }
show { [-1, :a].first ** -(2**63) }
show { [0, :a].first ** -(2**63) }
show { 2.pow(-(2**63)) }
show { (-1) ** -(2**63) }
show { [big, :a].first ** -(2**63) }
