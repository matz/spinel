def store_or_write
  a = [3, 1, 2, 2]
  c = a
  c[c.size + 1] ||= 9
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

def store_and_write(z)
  a = [3, 1, 2, 2]
  c = a
  n = nil
  n = 3 if z
  c[1] &&= n
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

store_or_write
store_and_write(nil)
