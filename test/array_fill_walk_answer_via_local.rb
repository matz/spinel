# As array_fill_walk_answer_handed_on, the wrapper answering the helper's
# value through a local of its own.
def add(list, v)
  list << v
  list.reverse_each { |x| x }
end
def wrap(l)
  r = add(l, 3)
  r
end
xs = []
add(xs, 1)
wrap(xs).concat(["s"])
p xs
