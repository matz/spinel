# An empty [] a helper pushes an Integer into, then pushes a String into
# the answer of an each walk over it: the String reaches the caller's
# Array.
def add(list)
  list << 1
  list.each { |x| x }.push("s")
  nil
end

xs = []
add(xs)
p xs
