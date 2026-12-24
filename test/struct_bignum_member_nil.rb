# spinel: int64
# An Integer that may be nil stays nil in a Bignum member, and with promotes.
K = Struct.new(:v, :w)
D = Data.define(:v)
W = Struct.new(:v, keyword_init: true)
class Sub < K; end
def f(x) = x
def may(i) = i > 0 ? i : nil
big = 2**70
n = ARGV.empty? ? nil : 3
p K.new(big, big).v, K.new(n).v, K.new(may(0)).v, K.new(may(4)).v, K.new(nil).v
p D.new(big).v, D.new(n).v, W.new(v: big).v, W.new(v: n).v, Sub.new(n).v
x = [K, 1]
p x[0].new(n).v, x[0].new(5).v
p f(big), f(n), f(may(0)), f(may(6))
p K.new(may(7), may(8)).to_a, K.new(may(0), may(0)).to_a
a = K.new(n)
p a.v.nil?, a.v == nil, a.to_a, a
case K.new(3).v
when 3 then p :w3
else p :no
end
b = 2**70
case b - b + 3
when 3 then p :w3
else p :no
end
e = D.new(big)
p e.with(v: 1).v, e.with(v: 0).v, e.with(v: n).v, e.with.v
s = K.new(big)
s.v = 2
p s.v
s.v = n
p s.v
