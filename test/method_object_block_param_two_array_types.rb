def rel2(a, p) = a.map(&p)
p rel2([1, 2], method(:Integer))
p rel2(["1"], method(:Integer))
