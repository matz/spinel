# spinel: int64
# spinel: gc-stress
# An endless Range counts past the largest fixed Integer: the block's
# parameter is all that holds the Bignum it is handed.
R = [9223372036854775805.., "z"]
def after(n, x) = [x, (1..20).map { |i| 2**70 + i }.size, n]
n = 0
p(R[0].sum { |x| n += 1; z = after(n, 0); break [x, z] if n == 6; x })
n = 0
p(R[0].sum(0) { |x, y| n += 1; z = after(n, 0); break [x, y, z] if n == 6; x })
n = 0
p(R[0].sum { |x, *y| n += 1; z = after(n, 0); break [x, y, z] if n == 6; x })
n = 0
p(R[0].uniq { |x| n += 1; z = after(n, 0); break [x, z] if n == 6; x })
n = 0
p(R[0].zip(R[0]) { |x, y| n += 1; z = after(n, 0); break [x, y, z] if n == 6 })
