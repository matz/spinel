# An empty [] a helper pushes an Integer into, walked with each whose
# answer, the same Array, is kept and pushed a String into: the String
# reaches the caller's Array.
def add(list)
  list << 1
  $kept = list.each { |x| x }
  nil
end

xs = []
add(xs)
$kept << "s"
p xs
