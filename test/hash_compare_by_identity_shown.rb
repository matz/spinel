# How a Hash in the identity mode shows: inspect, ==, hash, Marshal, freeze,
# as CRuby 4.0.10 answers.
a = +"k"
b = +"k"
h = {}
h.compare_by_identity
h[a] = 1
h[b] = 2
p h
puts h.inspect, h.to_s
v = {}
v[+"k"] = 1
v[+"k"] = 2
p h == v, v == h, h.eql?(v)
w = {}.compare_by_identity
w[a] = 1
w[b] = 2
p h == w
x = {}.compare_by_identity
x[a] = 2
x[b] = 1
p h == x
e1 = {}.compare_by_identity
e2 = {}
p e1 == e2, e1.hash == e2.hash, h.hash == w.hash
m = Marshal.load(Marshal.dump(h))
p m.compare_by_identity?, m.size, m.class
p Marshal.dump(e1).bytes.size, Marshal.dump(e2).bytes.size
s = { x: 1 }.compare_by_identity
p s, s == { x: 1 }, s.hash == { x: 1 }.hash
ms = Marshal.load(Marshal.dump(s))
p ms.compare_by_identity?, ms
p h.to_a, h.keys.map(&:object_id).uniq.size
f = h.dup.freeze
p f.compare_by_identity?, f.frozen?
begin
  f.compare_by_identity
  p :ok_frozen_again
rescue => ex
  p ex.class
end
begin
  { 1 => 2 }.freeze.compare_by_identity
rescue => ex
  p ex.class
end
