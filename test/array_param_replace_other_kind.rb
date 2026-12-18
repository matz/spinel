# replace through a parameter makes the caller's Array hold the other
# Array's elements, of whatever kind.
def swap(list)
  list.replace(["s", "t"])
end

xs = [1]
swap(xs)
p xs
p xs.map(&:upcase)
