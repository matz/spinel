a = +"same"
b = +"same"
h = {}.compare_by_identity
h[a] = 1
h[b] = 2
h[:nil] = nil
s = h.slice(a, b, :nil)
p s.compact.values, s.compact.compare_by_identity?
s.compact!
p s.values, s.compare_by_identity?
