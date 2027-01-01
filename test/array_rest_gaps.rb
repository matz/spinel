def copy_rest(z)
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 2] = 9 if z
  _x, *b = a
  i = 0
  while i < b.size
    v = b[i]
    p v
    i += 1
  end
end
copy_rest(nil)
copy_rest(1)

def float_rest(z)
  a = [3.0, 1.0, 2.0, 2.0]
  c = a
  c[c.size + 2] = 9.0 if z
  _x, *b, _last = a
  i = 0
  while i < b.size
    v = b[i]
    p v
    i += 1
  end
end
float_rest(nil)
float_rest(1)
