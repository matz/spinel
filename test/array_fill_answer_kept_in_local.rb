# An empty [] a helper pushes into and answers, whose answer is kept in a
# local that is only summed: both stay Integer Arrays.
def add(list, v)
  list << v
end
xs = []
add(xs, 1)
ys = add(xs, 2)
p ys.sum
p xs
