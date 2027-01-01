def copy_replace(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = [1]
  b.replace(a)
  i = 0
  while i < b.size
    v = b[i]
    p v
    i += 1
  end
end
copy_replace(nil)
copy_replace(1)

def copy_array_new(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  b = Array.new(a)
  i = 0
  while i < b.size
    v = b[i]
    p v
    i += 1
  end
end
copy_array_new(nil)
copy_array_new(1)
