# spinel: int64 -- the operands sit next to the sp_int limits.
# Under --int-overflow=promote, a boxed Integer pair whose +, - or * leaves
# the machine word returns a Bignum from the inline head of sp_poly_add,
# sp_poly_sub and sp_poly_mul.
vals = [2**62, -(2**62), 9223372036854775807, -9223372036854775808, 3, nil]
a = vals[0]
b = vals[1]
max = vals[2]
min = vals[3]
three = vals[4]

p a + a, b + b, a - b, b - a, a * three, b * three
p max + 1, min - 1, max * max, min * min, min * -1
p((max + 1).class, (min - 1).class, (max + 1 - 1).class)

x = vals[4]
20.times { x *= 3_000 }
p x
20.times { x /= 3_000 }
p x, x.class

s = vals[0]
i = 0
while i < 4
  s += a
  i += 1
end
p s, s > a, a < s, s >= s, s <= a
