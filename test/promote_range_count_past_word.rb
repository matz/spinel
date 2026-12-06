# spinel: int64
# Range#size and #count of an Integer Range holding 2**63 elements or more
# answer the Bignum, and an endless one counts Infinity.
def rid(x) = x
r = rid(0..9223372036854775807)
p r.size, r.count
w = rid(-9223372036854775808..9223372036854775807)
p w.size, w.count
p rid(-9223372036854775808..9223372036854775806).size
p rid(0...9223372036854775807).size
p rid(1..5).size
e = rid(1..)
p e.size, e.count
p (0..9223372036854775807).size
