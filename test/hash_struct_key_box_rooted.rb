# spinel: gc-stress
# A Hash literal pair, `h[k] = v`, `h[k] op= v`, `h[k] ||= v` or `h[k] &&= v`
# with a Rational, Complex or Range key and a value whose boxing allocates:
# the key's box is rooted before the value is boxed. The two boxes were
# sibling arguments of the set, and the value's allocation collected the
# key's.
r = Rational(-1, 4)
s = Rational(3, 7)
c = Complex(1, 2)
d = Complex(3, -1)
g = (1..3)
q = (4...9)
rg = (1..4)
i = 0
while i < 30
  a1 = {r => s}
  a2 = {c => d}
  a3 = {r => c}
  a4 = {r => s, s => r}
  h = {}
  h[r] = s
  a5 = {g => q}
  h2 = {}
  h2[g] = q
  x = (h2[q] = r)
  o1 = {r => s}; o1[r] += s
  o2 = {}; o2[r] ||= s
  o3 = {r => s}; o3[r] &&= c
  o4 = {rg => s}; o4[rg] *= s
  o5 = {}; o5[c] ||= "v" * 2
  o6 = Hash.new(s); o6[r] += 1r
  e1 = {r => s}; y1 = (e1[r] += s)
  e2 = {}; y2 = (e2[r] ||= s)
  e3 = {r => s}; y3 = (e3[r] &&= c)
  i += 1
end
p a1, a2, a3, a4, h, a5, h2, x
p o1, o2, o3, o4, o5, o6
p e1, e2, e3, y1, y2, y3
