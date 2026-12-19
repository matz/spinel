k = +"x"
h = {}.compare_by_identity
h[k] = 1
s = h.slice(k)
p s.compare_by_identity?, s[k], s.keys.first.equal?(k)
