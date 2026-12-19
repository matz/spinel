# An empty [] a helper pushes into and walks, yielded by its owner to a
# block that pushes a String into it: the String reaches the Array.
def outer
  xs = []
  add(xs, 1)
  yield xs
  p xs
end
def add(list, v)
  list << v
  list.each { |q| q }
  nil
end
outer { |l| l << "s" }
