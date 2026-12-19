# An empty [] a helper pushes Integers into, then walks with each,
# each_with_index and reverse_each, whose values it throws away: the
# walks hand the block elements and answer the Array, which nothing keeps.
def add(list, v)
  list << v
  list.each { |x| x }
  list.each_with_index { |x, i| x + i }
  list.reverse_each { |x| x }
  nil
end

xs = []
add(xs, 1)
add(xs, 2)
p xs, xs.sum
