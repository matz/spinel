# A store's slow path in a loop that caches array headers reads again only the
# headers whose array is the one stored into. These loops store past an array's
# end (it grows, and its data may move) and read it on under another name.

# an Integer array grown through one name, read through another
def grow_alias(n)
  a = [1, 2, 3]
  b = a
  s = 0
  i = 0
  while i < n
    a[i + 3] = i * 10
    s += b[i + 3] + b[i]
    i += 1
  end
  [s, b.length]
end
p grow_alias(200)

# an op-write at a negative index takes the slow path, read through another name
def opw_alias(n)
  a = Array.new(4, 1)
  b = a
  t = 0
  i = 0
  while i < n
    a[(i % 4) - 4] += i
    t += b[i % 4]
    i += 1
  end
  [t, b]
end
p opw_alias(10)

# a Float array grown through a store, read through a second name
def grow_float(n)
  f = [0.5]
  g = f
  s = 0.0
  i = 0
  while i < n
    f[i + 1] = i * 0.25
    s += g[i + 1] + g[0]
    i += 1
  end
  [s, g.length]
end
p grow_float(100)

# two arrays, one grown: the other's header stays as cached
def two_arrays(n)
  a = [0]
  c = [7, 8, 9]
  s = 0
  i = 0
  while i < n
    a[i + 1] = c[i % 3]
    s += a[i] + c[i % 3]
    i += 1
  end
  [s, a.length, c]
end
p two_arrays(50)

# the same array passed twice, grown inside a times block
def twice(x, y, n)
  s = 0
  n.times do |i|
    x[x.length] = i
    s += y[i] + y.length
  end
  s
end
z = [5]
p twice(z, z, 30)
p z.length
