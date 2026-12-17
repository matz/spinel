# Proc composition with an operand in a local that may also hold nil:
# the composed proc is handed the value boxed.
c = ->(s) { s.inspect }
e = ->(n) { n.to_s }
e = nil if ARGV.size > 99
p((c << e).call(5))
c2 = ->(s) { s.upcase }
d = ->(n) { "n#{n}" }
p((c2 << d).call(5))
ARGV.size > 99 && (d = nil)
d3 = ->(n) { n * 10 }
d3 = nil if ARGV.size > 99
p((c << d3).call(5))
f = ->(x) { x + 1 }
g = ->(y) { [y, y.class] }
f = nil if ARGV.size > 99
p((g << f).call(2))
h = proc { |z| z.to_s * 2 }
h = nil if ARGV.size > 99
p((c << h).call(7))
p((h >> c).call(8))
