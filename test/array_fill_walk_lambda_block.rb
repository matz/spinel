# An empty [] a helper pushes Integers into and walks with reverse_each,
# handing it a literal lambda as its block: the walk keeps the Array an
# Integer Array.
def add(list)
  list << 1
  list.reverse_each(&->(x) { x })
  nil
end

xs = []
add(xs)
add(xs)
p xs.sum
