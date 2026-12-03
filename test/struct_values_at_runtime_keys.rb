# Struct#values_at with keys read at run time beside a Range: an index in a
# local, a Range with an end in a local, a Range in a local, a splat, and
# the errors CRuby raises for each kind of key.
S = Struct.new(:x, :y, :z)
m = S.new(1, 2, 3)
k = 2
p m.values_at(0..1, 2)
p m.values_at(k, 0)
p m.values_at(0..1, k)
p m.values_at((k; 0..1), k)
hi = 1
p m.values_at(0..hi)
p m.values_at(hi..)
r = 1..5
p m.values_at(r, 0)
fr = 1.0..2.0
p m.values_at(fr)
p m.values_at(-2.., ..1, 0...0)
p m.values_at(-1..0, 3..4, k)
f = 1.5
p m.values_at(f, 0..0)
a = [2, 0..1]
p m.values_at(*a)
p m.values_at(*a, k)
[[-4..1], [5], [-4], [:x], ["x"], [nil]].each do |ks|
  p((m.values_at(0..0, *ks) rescue [$!.class, $!.message]))
end
p m.values_at(0..k)
def pick(st, *ks) = st.values_at(*ks)
p pick(m, 0..1, 2)
p m.values_at(0..., -3...-1, 0..-5, 2...)
