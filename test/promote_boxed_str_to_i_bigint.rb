# spinel: int64
# Under --int-overflow=promote, a String held in a box (a Hash value beside
# an Integer) reads a value past the machine word as a Bignum through #to_i,
# #to_i(base), #hex, #oct and Integer(), as a String-typed receiver does,
# where each raised RangeError.
h = {a: "123456789012345678901234567890", b: 1, c: "0x123456789012345678901234567890"}
s = h[:a]
t = h[:c]
p s.to_i
p s.to_i(16)
p s.hex
p t.oct
p Integer(s)
p Integer(t)
p Integer(s, 16)
p Integer(s, exception: false)
p Integer(s, 8, exception: false)
p Integer(s + "x", exception: false)
begin
  Integer(s + "x")
rescue ArgumentError => e
  p e.message
end
x = s.to_i
p x + 1
u = h[:b]
p Integer(u), u.to_i
