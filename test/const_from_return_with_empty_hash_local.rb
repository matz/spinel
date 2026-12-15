# A constant or a global written from a method whose Array holds an empty
# `{}` local: the local is typed only after the fixpoint, and the write
# takes the general Array the method then returns.
def pair
  h = {}
  ["a", h]
end
C = pair
p C
$g = pair
p $g
D = pair
D[1]["k"] = 1
p D, D.size
def ints
  a = []
  [1, a]
end
E = ints
p E
