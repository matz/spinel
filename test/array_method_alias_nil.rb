def store_method_push
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  c = a
  c.method(:push).call(h[5])
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

def store_each_method_push
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  c = a
  [h[5], 3].each(&c.method(:push))
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

def store_method_index_write
  a = [3, 1, 2, 2]
  c = a
  c.method(:[]=).call(6, 9)
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

store_method_push
store_each_method_push
store_method_index_write
