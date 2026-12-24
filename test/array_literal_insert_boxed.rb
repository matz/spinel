# An Array literal given a value its typed slots cannot hold by insert, unshift, prepend or fill.
v = [1, "a"][1]
p [3].insert(0, v)
p [3].insert(1, v, 4)
p [3].insert(-1, v)
p [3].unshift(v), [3].prepend(v, 4)
p [3, 4].fill(v)
p [3.5].insert(0, v)
p ["x"].unshift([1, "a"][0])
def m(v) = [3].insert(0, v)
p m(v)
a = [3]
a.insert(0, v)
p a
# a value of the elements' kind, and nil
p [3].insert(0, 4), [3].unshift([1, 2][0]), [3].insert(0, nil)
