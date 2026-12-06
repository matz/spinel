# spinel: int64
# A blockless walk of a boxed endless Integer Range (each_slice, each_cons,
# an external enumerator) steps past 2**63 - 1 into Bignums, as CRuby does
# and as the arithmetic sequence of an endless step does, where the step
# wrapped to -2**63.
def rid(x) = x
e = rid(9223372036854775806..)
b = [e, "s"][0]
p b.each_slice(2).first(2)
p b.each_cons(2).first(3)
p rid(1..).each_slice(2).first(2)
p [b, 1][0].step(2).first(3)
