def id(v) = v
def bump(t)
  t[0][1] += 0.5
end
def pass(t) = bump(t)
g = [[0, 0], [0, 0]]
pass(id(g))
p g
h = [[1, 2], [3, 4]]
bump(id(h))
p h
