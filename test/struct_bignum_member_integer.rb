# spinel: int64
# A Struct or Data member that takes a Bignum in one construction takes an
# Integer in another.
S = Struct.new(:v, :w)
D = Data.define(:v)
K = Struct.new(:v, keyword_init: true)

def pos(i) = S.new(i, 1)
def kw(i) = S.new(v: i)
def dpos(i) = D.new(i)
def dkw(i) = D.new(v: i)

big = 2**70
p S.new(big).v, S.new(1).v, S.new(v: big).v, S.new(v: 2).v
p D.new(big).v, D.new(3).v, D.new(v: big).v, D.new(v: 4).v
p K.new(v: big).v, K.new(v: 5).v
a = (0...300).map { |i| pos(i) }
b = (0...300).map { |i| kw(i) }
c = (0...300).map { |i| dpos(i) }
d = (0...300).map { |i| dkw(i) }
200.times { |i| "z#{i}" * 3 }
[a, b, c, d].each { |l| p l.each_with_index.count { |o, i| o.v == i } }
x = S.new(6)
x.v = 7
p x.v, x[0], S.new(8).to_a[0], S.new(*[9]).v, S[10].v

p S.new(*[11]).v, S.new(**{v: 12}).v, D.new(**{v: 13}).v, S.send(:new, 14).v
p [S, 1][0].new(15).v, D.new(16).with(v: 17).v, S.new(ARGV.empty? ? nil : 18).v
