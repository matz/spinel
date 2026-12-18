# An empty [] a helper pushes into and also stores in a global is the
# global's Array: a String pushed through the global reaches it.
def keep(list)
  list << 1
  $kept = list
end

xs = []
keep(xs)
$kept << "s"
p xs
p xs.size
