# An empty [] a helper pushes into and walks, also handed to a method that
# keeps it in a global: a String pushed through the global reaches the
# caller's Array.
def add(l, v)
  l << v
  l.each { |x| x }
  nil
end
def add0(l, v)
  l << v
  nil
end
def show(a)
  yield a
  nil
end
def keep(a)
  $kept = a
  nil
end
xs = []
add(xs, 1)
keep(xs); $kept << :t
p xs.map { |e| e.to_s }
