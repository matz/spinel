def copy_shift(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = a.shift(6)
  i = 0
  while i < b.size
    v = b[i]
    p v
    i += 1
  end
end
copy_shift(nil)
copy_shift(1)

def copy_pop(z)
  a = [3.0, 1.0, 2.0, 2.0]
  c = a
  c[c.size + 2] = 9.0 if z
  b = a.pop(3)
  i = 0
  while i < b.size
    v = b[i]
    p v
    i += 1
  end
end
copy_pop(nil)
copy_pop(1)
