# An explicit return that ends a method answers its value as the bare tail
# does: one Array of Integer rows, and two values as one Array of rows.

def pair_of_rows
  a = [1, 2]
  b = [3]
  return a, b
end

def duo
  c = [4, 5]
  return c, [6]
end

def single
  c = [7]
  return [c, [8]]
end

x, y = pair_of_rows
p x.sum + y.sum
t = duo
p t[0].sum + t[1][0]
s = single
p s[0].sum + s[1][0]
