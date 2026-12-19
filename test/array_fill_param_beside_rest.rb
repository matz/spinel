# A method that pushes into a parameter ahead of a rest parameter fills the
# empty [] its caller passes, as one without the rest parameter does: the
# rest parameter ends the positional ones, so the argument is bound to it.

def add(xs, *unused)
  xs << 1
  nil
end

ys = []
add(ys)
add(ys, 2)
p ys.sum

def put(xs, y = 2, *rest, k: 1)
  xs << y
  nil
end

zs = []
put(zs)
put(zs, 3, 4, k: 5)
p zs.sum
