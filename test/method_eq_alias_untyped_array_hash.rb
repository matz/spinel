x = []
p x.method(:size) == x.method(:length)
p x.method(:append) == x.method(:push)
h = {}
p h.method(:size) == h.method(:length)
p h.method(:store) == h.method(:[]=)
