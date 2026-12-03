# An Integer's step by a step held boxed that is a Float walks Floats, as
# CRuby's does, with a limit, with no limit (until the block breaks) and
# through by:, rather than cutting 0.5 to 0 ("step can't be 0").
st = [0.5, "x"][ARGV.size]
1.step(2, st) { |v| p v }
1.step(nil, st) { |v| p v; break if v >= 2 }
1.step(by: st, to: 2) { |v| p v }
p 1.step(2, st).to_a
p 1.step(2.0, st).to_a
r = 0
3.step(1, -st) { |v| r += v }
p r
i = [2, "x"][ARGV.size]
1.step(nil, i) { |v| p v; break if v > 4 }
1.step(5, i) { |v| p v }
q = [Rational(1, 2), "x"][ARGV.size]
1.step(nil, q) { |v| p v; break if v >= 2 }
u = [0.1, "x"][ARGV.size]
a = []
1.step(nil, u) { |v| a << v; break if a.size == 12 }
p a
w = [-0.25, "x"][ARGV.size]
1.step(nil, w) { |v| next if v == 0.5; p v; break if v < 0 }
f = [Float::INFINITY, "x"][ARGV.size]
1.step(nil, f) { |v| p v }
k = 0
1.step(nil, i) { |v| k += 1; next if v < 7; break }
p k
z = [0.0, "x"][ARGV.size]
begin
  1.step(nil, z) { break }
rescue => e
  p [e.class, e.message]
end
