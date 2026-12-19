# An empty [] a helper pushes into and walks, also handed alone to a method
# whose optional parameter comes before a required one: the argument binds
# the required parameter. Where that keeps it in a global, a String pushed
# through the global reaches the caller's Array; where it only pushes an
# Integer, the Array is still filled.

def add(list)
  list << 1
  list.each { |x| x }
  nil
end

def keep(a = 3, xs)
  $g = xs
  a
end

def put(a = 3, xs)
  xs << 2
  a
end

ys = []
add(ys)
keep(ys)
$g << "s"
p ys

zs = []
add(zs)
put(zs)
p zs.sum
