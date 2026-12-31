def store_in_parens
  a = [3, 1, 2, 2]
  c = a
  (d = c)[6] = 9
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

def store_chained_names
  a = [3, 1, 2, 2]
  c = a
  d = e = c
  d[6] = 9
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

def store_begin_ensure
  a = [3, 1, 2, 2]
  c = a
  d = begin
    c
  ensure
    1
  end
  d[6] = 9
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

store_in_parens
store_chained_names
store_begin_ensure
