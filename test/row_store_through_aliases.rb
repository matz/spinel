# A row of a nested Array, stored into through a chain of locals that each name
# it: the row is built as one that can hold the value however long the chain.
rows = [["a", "b"], ["c"]]
r0 = rows.first
r1 = r0
r2 = r1
r3 = r2
r4 = r3
r4 << 1
p rows, r0
def long
  xs = [["x", "y"], ["z"]]
  a = xs[0]
  b = a
  c = (b)
  d = c
  e = d
  f = e
  g = f
  h = g
  i = h
  j = i
  j << :s
  p xs
end
long
def held
  xs = [["a"], ["b"]]
  a = xs.last
  b = a
  c = b
  d = c
  e = d
  m = e.method(:concat)
  m.call([2.5])
  p xs
end
held
# names that go round
def round(n)
  xs = [["a"], ["b"]]
  a = xs.first
  b = a
  c = b
  n.times do
    a = c
    c = b
    b = a
  end
  c << 1
  p xs
end
round(3)
