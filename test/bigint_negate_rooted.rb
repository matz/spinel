# spinel: gc-stress
# -f(k), where f returns a Bignum and allocates on the way, is the negated
# value on each iteration: the 0 that sp_bigint_sub subtracts from was made
# before the call and collected by it.
Z = 2 ** 64

def big(k)
  parts = ["a" * (k % 50), "b" * (k % 30)]
  Z * (k + 1) + parts.size
end

bad = 0
k = 0
while k < 200
  n = -big(k)
  bad += 1 unless n == 0 - big(k)
  k += 1
end
p bad
p(-big(3))
