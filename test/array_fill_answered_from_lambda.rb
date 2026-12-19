# An empty [] a helper pushes Integers into and answers, called with the
# Array from inside a lambda that returns the helper's value: a String
# pushed through what the lambda answers reaches the caller's Array.
def add(list, v)
  list << v
  list.each { |x| x }
end
def mk
  ys = []
  add(ys, 1)
  g = lambda { return add(ys, 2) }
  r = g.call
  r << "s"
  p ys
  nil
end
mk
