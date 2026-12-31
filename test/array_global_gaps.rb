def held_by_global(z)
  a = [3, 1, 2, 2]
  $kept = a
  c = $kept
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

held_by_global(nil)
held_by_global(1)

def float_by_global(z)
  a = [3.5, 1.5, 2.5, 2.5]
  $floats = a
  c = $floats
  c[c.size + 2] = 9.5 if z
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

float_by_global(nil)
float_by_global(1)
