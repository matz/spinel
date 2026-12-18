# An empty [] a helper pushes into and stores as a Hash value: a String
# pushed through the Hash reaches the caller's Array.
H = {}
def keep(list)
  list << 1
  H[:k] = list
end

xs = []
keep(xs)
H[:k] << "s"
p xs
