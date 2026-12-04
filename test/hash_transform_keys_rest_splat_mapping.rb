# transform_keys through a rest's splat (`t.transform_keys(*a, &b)`): the
# arm that takes the mapping maps the keys by it, with the block for the
# keys it does not name, as a call written with the mapping does.

def k(t, *a, &b) = t.transform_keys(*a, &b)
p k({a: 1, b: 2}, {a: :x})
p k({a: 1, b: 2}) { |x| x.to_s }
p k({a: 1, b: 2}, {a: :x}) { |x| x.to_s }
p k({a: 1, b: 2}, {b: :y, c: :z})
p k({a: 1}).class

def kb(t, *a, &b) = t.transform_keys!(*a, &b)
h = {a: 1, b: 2}
p kb(h, {a: :x})
p h
p kb(h) { |x| x.to_s }
p h
