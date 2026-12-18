k = [1]
h = {k => 42, [2] => nil}
k << 2
p h.compact!
p h[k], h.values, h.keys
