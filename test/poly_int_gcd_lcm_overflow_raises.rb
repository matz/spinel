# spinel: int64 -- the operands sit at the sp_int limits.
# spinel: not-cruby -- fixed-width overflow raises instead of promoting to Bignum.
# gcd, lcm and ceildiv on a boxed Integer pair whose answer leaves int64
# raise RangeError in the default mode, as the typed path does; they wrapped
# silently (`(2**63-1).lcm(2)` was -2). promote_poly_int_gcd_lcm_overflow.rb
# pins the Bignums promote answers.
box = [0, "s"]
a = box[0]; a = 9223372036854775807
m = box[0]; m = -9223372036854775808
def t(label)
  print label, ": "
  p yield
rescue RangeError => e
  puts "RangeError: #{e.message}"
end
t("lcm")         { a.lcm(2) }
t("lcm min")     { m.lcm(1) }
t("lcm min 2")   { m.lcm(2) }
t("lcm 1 min")   { 1.lcm(m) }
t("gcd min 0")   { m.gcd(0) }
t("gcd min min") { m.gcd(m) }
t("ceildiv")     { m.ceildiv(-1) }
t("gcdlcm")      { m.gcdlcm(2) }
t("lcm fits")    { a.lcm(a) }
t("lcm fits -1") { a.lcm(-1) }
t("lcm 0")       { m.lcm(0) }
t("gcd fits")    { m.gcd(6) }
t("ceildiv 1")   { m.ceildiv(1) }
t("ceildiv 2")   { m.ceildiv(2) }
t("ceildiv max") { a.ceildiv(-1) }
