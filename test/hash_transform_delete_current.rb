# A deleted entry stays absent. Its successor still gets its own callback.
h = {a: 1, b: 2}
h.transform_values!.each do |v|
  p v
  h.delete(:a) if v == 1
  v * 10
end
p h[:a], h[:b], h.size

# Removing a later entry must instead advance past the current one.
h = {a: 1, b: 2, c: 3}
h.transform_values! do |v|
  p v
  h.delete(:c) if v == 1
  v * 2
end
p h[:a], h[:b], h[:c], h.size
