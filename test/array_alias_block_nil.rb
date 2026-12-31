def store_map_bang
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  c = a
  c.map! { |x| h[x] }
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

def store_fill_block
  a = [3, 1, 2, 2]
  h = { 1 => 2 }
  c = a
  c.fill { |i| h[i] }
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

store_map_bang
store_fill_block
