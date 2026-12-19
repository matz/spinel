# An empty [] a helper pushes into and answers through a walk, handed to
# it again under another local's name: a String pushed through the answer
# reaches the caller's Array.
def add(list, v)
  list << v
  list.each { |x| x }
end
xs = []
add(xs, 1)
zs = xs
add(zs, 2) << "s"
p xs
