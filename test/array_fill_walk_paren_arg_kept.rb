# An empty [] handed in parentheses to a helper that pushes into it and
# walks it, then to a method that keeps it in a global: a String pushed
# through the global reaches the caller's Array.
$g = nil
def add(l, v)
  l.each { |x| x }
  l << v
  nil
end
def keep(a)
  $g = a
  nil
end
xs = []
add((xs), 1)
keep(xs)
$g << "s"
p xs
