# `S = k.new(:x, :y)` with k the Struct class held in a value of more than
# one type (a local also assigned nil, an element of a mixed Array, a
# method's answer): the class S holds builds instances of the members'
# arguments, and the constant names it.

k = Struct
k = nil if ARGV.size > 99
S = k.new(:x, :y)
s = S.new(1, 2)
p s.x, s.y
p S.members, S.new(1, 2).to_a
p S.new(Rational(1, 3), 2).to_a
p S.new("a", [3]).to_a
p S.new(1, 2)

T = [Struct, 1][0].new(:a, :b)
p T.new(1, 2)

def y(v) = yield(v)
y(1) { |e| e }
U = y(Struct) { |e| e }.new(:c, :d)
p U.new(1, 2)

V = k.new(:x)
p V.new(5).x

w = k.new(:p, :q)
p w.new(1, 2).to_a
p k.new(:m).new(7).to_a

d = Data
d = nil if ARGV.size > 99
D = d.define(:x, :y)
p D.new(1, 2).to_h

P0 = Struct.new(:u, :v)
c = [P0, Struct][ARGV.size]
p c.new(3, 4)
