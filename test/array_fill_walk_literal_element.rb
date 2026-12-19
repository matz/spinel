# An empty [] a helper pushes into and walks, later put in an Array
# literal whose block hands each element to the helper again: a String
# pushed through the answer reaches the caller's Array.
def add(list, v)
  list << v
  list.each { |x| x }
end
xs = []
add(xs, 1)
ys = [xs].map { |l| add(l, 3) }
ys[0].concat(["s"])
p xs
