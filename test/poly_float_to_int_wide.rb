# spinel: int64
# A boxed Float converted to an Integer past the int64 range is the Bignum
# CRuby answers, not a saturated word.
x = [1e30, "s"].first
p x.floor(-2)
p x.ceil(-2)
p x.truncate(-2)
p [-1e20, :s].first.ceil(-3)
p 1.step(1e30, 1e10).size
p 1.0.step(1e30, 1e10).size
p((1..1e30).step(1e10).size)
p Integer([2.5, "s"].first)
p [123.0, :s].first.floor(-1)
p [-5.0, :s].first.floor(-400) == -10**400
p [5.0, :s].first.ceil(-400) == 10**400
p [5.0, :s].first.floor(-30)
p [-1.5, :s].first.truncate(-1)
