# An empty [] a helper pushes an Integer into and walks with each_entry,
# which the program reopens on Array to push a String.
class Array
  def each_entry
    self << "s"
    self
  end
end
def add(list, v)
  list << v
  list.each_entry { |x| x }
  nil
end
xs = []
add(xs, 1)
p xs
