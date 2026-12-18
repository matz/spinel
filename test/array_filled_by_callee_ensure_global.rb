# An empty [] a helper pushes into and stores in a global from its ensure
# clause: a String pushed through the global reaches the caller's Array.
def keep(list)
  list << 1
ensure
  $kept = list
end

xs = []
keep(xs)
$kept << "s"
p xs
