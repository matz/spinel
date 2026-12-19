# An empty [] a helper pushes into and answers through a walk, handed on
# by a wrapper that answers the helper's value: a String pushed through
# the wrapper's value reaches the caller's Array.
def add(list, v)
  list << v
  list.each { |x| x }
end
def wrap(l) = add(l, 3)
xs = []
add(xs, 1)
wrap(xs) << "s"
p xs
