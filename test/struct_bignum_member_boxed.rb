# spinel: int64
# A boxed value or nil given to a Bignum member keeps its value.
K = Struct.new(:v, :w)
D = Data.define(:v, :w)
def b(i) = [i, "s"][0]
big = 2**70
x = K.new(big, big)
p K.new(b(3), b(4)).to_a, K.new(b(nil), 1).to_a
x.v = b(5)
x[:w] = b(6)
p x.v, x.w
x.v, x.w = 7, 8
p x.to_a
p D.new(big, big).with(v: b(9)).v, D.new(big, big).with(**{v: 10}).v, D.new(big, big).with(v: 11, w: 12).to_h
a = (0...200).map { |i| K.new(i, i + 1) }
200.times { |i| "z#{i}" * 3 }
p a.each_with_index.count { |o, i| o.v == i && o.w == i + 1 }
