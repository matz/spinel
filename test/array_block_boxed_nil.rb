def store_map_bang_choice(z)
  a = [3, 1, 2, 2]
  n = nil
  n = 3 if z
  c = a
  if z.nil?
    c.map! { |x| x > 1 ? x : n }
  end
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

store_map_bang_choice(nil)
