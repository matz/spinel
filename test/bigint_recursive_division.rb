# spinel: int64 -- the values are Bignums
# Integer#/, #%, #divmod and #to_s on operands past the recursive division
# threshold (40 limbs), with the four sign combinations.
def show(a, b)
  [[a, b], [-a, b], [a, -b], [-a, -b]].each do |x, y|
    q, r = x.divmod(y)
    p [q & 0xffff, r & 0xffff, q.bit_length, r.bit_length,
       x / y == q, x % y == r, q * y + r == x]
  end
end

b = 7 ** 2200
show(3 ** 8000, b)
show(3 ** 20000, 7 ** 4000)
show(11 ** 3000, 7 ** 3000)
q = 5 ** 5000
show(q * b, b)
show(q * b - 1, b)
show(q * b + 1, b)
show(q * b + b - 1, b)
show(2 ** 12800 - 1, b)
show(3 ** 9000, 2 ** 3200 - 1)
show(3 ** 9000, 2 ** 3200 + 1)
c = 2 ** 6400 - 2 ** 3000 - 1
show(c * 2 ** 6400 + (c >> 1), c)

[3 ** 40000, -(7 ** 20000), 10 ** 15000, 10 ** 15000 - 1].each do |x|
  s = x.to_s
  p [s.size, s[0, 30], s[-30, 30]]
end
