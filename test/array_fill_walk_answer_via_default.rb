# An empty [] a helper pushes into and answers through a walk, reached by a
# wrapper through a default parameter: a String pushed through the answer
# reaches the caller's Array.
def add(list, v)
  list << v
  list.each { |x| x }
end
def wrap(l, m = l) = add(m, 3)
xs = []
add(xs, 1)
wrap(xs) << "s"
p xs
