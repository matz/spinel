# An empty [] a helper pushes into and walks, later handed through a
# Method object's call to an identity method: a String pushed through the
# answer reaches the caller's Array.
def add(list, v)
  list << v
  list.each { |x| x }
  nil
end
def get(list) = list
xs = []
add(xs, 1)
r = method(:get).call(xs)
r << "s"
p xs
