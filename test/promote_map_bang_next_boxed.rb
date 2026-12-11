# spinel: int64 -- 2^63 - 1 is an Integer past 2^31; not run on a 32-bit target
# --int-overflow=promote: an Integer Array's map! / collect! / fill whose
# block hands `next` an arithmetic value (boxed, it may promote) beside an
# Integer tail stores what the block answered, a Bignum included.
a = [3, 1, 2]
p(a.dup.map! { |q| next q + 1 if q == 3; q })
p(a.dup.collect! { |q| next q * 2 if q == 1; q })
b = [9223372036854775807, 1]
b.map! { |q| next q + 1 if q > 1; q }
p b
p([9223372036854775807, 1].map! { |q| next q + 1 if q > 1; q })
c = [9223372036854775807, 1]
c.map!.with_index { |q, i| next q + 1 if i == 0; q }
p c
d = [3, 1, 2]
d.fill { |i| next i + 1 if i == 0; i }
p d
def bump(xs) = xs.map! { |q| next q + 10 if q > 1; q }
p bump([3, 1])
def ones(xs) = xs.fill { |i| next i + 1 if i == 0; i }
p ones([3, 1, 2])
