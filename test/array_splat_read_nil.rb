def copy_splat(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = [*a]
  i = 0
  while i < b.size
    v = b[i]
    p v
    i += 1
  end
end
copy_splat(nil)
copy_splat(1)

def copy_push_splat(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = [1, 2]
  b.push(*a)
  i = 0
  while i < b.size
    v = b[i]
    p v
    i += 1
  end
end
copy_push_splat(nil)
copy_push_splat(1)
