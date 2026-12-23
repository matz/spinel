h = [{a: 1, b: 2}, 1][0]
v = h.transform_values!
p v.peek, v.next
k = h.transform_keys!
p k.peek, k.next
h = [{a: 1, b: 2}, 1][0]
v = h.transform_values!
p v.to_a
h = [{a: 1, b: 2}, 1][0]
k = h.transform_keys!
p k.to_a
h = {a: 1, b: 2}
w = h.transform_keys!
w.each { |k| k == :a ? :b : :done }
p h
