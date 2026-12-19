# An empty [] a helper pushes an Integer into, walked with each and then
# map! into Strings on the walk's answer: the Strings reach the caller's
# Array.
def add(list, v)
  list << v
  list.each { }.map! { |x| x.to_s }
  nil
end
xs = []
add(xs, 1)
p xs
