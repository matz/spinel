# spinel: int64 -- the operands sit at the sp_int limits.
# --int-overflow=promote: gcd, lcm and ceildiv on a boxed Integer pair whose
# answer leaves int64 are the Bignum, as in CRuby. (promote-only: the
# default mode raises RangeError here, poly_int_gcd_lcm_overflow_raises.rb.)
box = [0, "s"]
a = box[0]; a = 9223372036854775807
m = box[0]; m = -9223372036854775808
p a.lcm(2)
p m.lcm(1)
p m.lcm(2)
p 1.lcm(m)
p m.gcd(0)
p m.gcd(m)
p m.ceildiv(-1)
p m.gcdlcm(2)
p a.lcm(a)
p a.lcm(-1)
p m.lcm(0)
p m.gcd(6)
p m.ceildiv(1)
p m.ceildiv(2)
p a.ceildiv(-1)
