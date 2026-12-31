def by_itself(z)
  a = [3, 1, 2, 2]
  c = a.itself
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end
by_itself(nil)
by_itself(1)

def by_array_call(z)
  a = [3, 1, 2, 2]
  c = Array(a)
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end
by_array_call(nil)
by_array_call(1)

def float_by_itself(z)
  a = [3.5, 1.5, 2.5, 2.5]
  c = a.itself
  c[c.size + 2] = 9.5 if z
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end
float_by_itself(nil)
float_by_itself(1)
