# A computed send of a reduce with a run-time list and a Proc: the empty list is the block's form, on each class
def handed(r, name, list, b) = r.send(name, *list, &b)
sum = proc { |a, b| a + b }
p handed([3, 1], "reduce", [], sum)
p handed({ a: 1 }, "reduce", [], sum)
p handed(1..3, "reduce", [], sum)
