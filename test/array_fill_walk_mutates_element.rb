# An empty [] a helper pushes Arrays into, then walks with each_with_index
# and pushes a String into the first element: the element is an Array the
# String reaches.
def add(list, v)
  list << v
  list.each_with_index { |a, i| a << "s" if i == 0 }
  nil
end

xs = []
add(xs, [])
add(xs, [2])
p xs
