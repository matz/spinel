# spinel: int64
# An Integer past the word stored through a boxed holder into an Array of
# Integers makes it a general Array where it stands, as a store of another
# kind does: every other boxed holder sees the Bignum.
def big(i) = [2**70, -(3**50), 2**64 + 1][i]
def t(n)
  v = yield
  puts "#{n}: #{v.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end
tbl = [[1, 2], [3, 4]]
h = { t: tbl }
row = [h[:t][0], 1]
t(1) { h[:t][0][1] = big(0); [h[:t], row[0], tbl, row[0].equal?(h[:t][0])] }
t(2) { r = row[0]; [r.sum, r.max, r.map { |x| x * 2 }, r.last.class, r.size] }
g = { r: [5, 6].map { |x| x + 1 } }
al = [g[:r], 0]
t(3) { g[:r] << big(1); [g[:r], al[0]] }
t(4) { g[:r][0] = big(2); [g[:r], al[0], al[0].sum] }
t(5) { al[0].push(1); row[0].unshift(big(1)); [g[:r], h[:t][0]] }
