# An explicit `return` that ends a method answers its value as a tail value
# does: a table of Integer rows returned that way keeps its typed form.
def pair_of_rows
  return [[4, 5], [6]]
end

t = pair_of_rows
p t[0].sum + t[1][0]
t[1] << 4
p t[1].sum

def early(f)
  return [[1, 2], [3]] if f
  [[7], [8, 9]]
end

e = early(true)
p e[0].sum + e[1][0]
e2 = early(false)
p e2[0][0] + e2[1][1]

def grid
  return [[1.5, 2.0], [0.5]]
end

g = grid
p g[0][1] + g[1][0]
