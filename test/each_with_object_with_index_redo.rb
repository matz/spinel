# redo runs the body of an each_with_object.with_index block again: the index
# and the pair stay as they are
a = []
[7].each_with_object(a).with_index(3) do |(x, m), i|
  m << i
  redo if m.size == 1
end
p a
b = []
n = 0
[7, 8].each_with_object(b).with_index do |pair, i|
  n += 1
  pair[0] += 10
  redo if n == 1
  b << pair[0] << i
end
p b
