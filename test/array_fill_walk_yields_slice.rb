# An empty [] a helper pushes an Integer into, then walks with each_slice,
# whose block pushes a String into each slice: the slices are new Arrays,
# so the caller's Array keeps only the Integer.
def add(list, v)
  list << v
  list.each_slice(1) { |s| s << "s" }
  nil
end

xs = []
add(xs, 1)
p xs
