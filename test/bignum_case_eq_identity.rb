# spinel: int64
S = Struct.new(:v)
s = S.new(2**70)
big = 2**70
p 3.0 === s.v, (2**70).to_f === s.v, 3r === s.v, 3 === s.v
p s.v.equal?(big), big.equal?(3), 3.0 === big
s.v = 3
p 3.0 === s.v, 3r === s.v, s.v.equal?(3), 3 === s.v
# 3r == a small value in a Bignum local
b = 2**70
b = b - b + 3
p 3r == b, 3r === b
