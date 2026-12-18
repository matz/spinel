# A keyword_init Struct class held in a value that may hold another type
# inspects as `K(keyword_init: true)`, as the constant does; its to_s and
# name stay the bare name, and other classes print as before.
K = Struct.new(:a, :b, keyword_init: true)
class QQ < K; end
P = Struct.new(:x)
c = K
c = 1 if ARGV.size > 99
p c
p c.keyword_init?
puts c.inspect
puts c.to_s, "#{c}", c.name
d = [QQ, :x][0]
p d.inspect
p d
e = [P, 1][0]
p e
p [Integer, 1][0]
p [K, QQ, P, String]
p K
