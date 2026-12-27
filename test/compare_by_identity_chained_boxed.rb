# compare_by_identity on a boxed Hash, read out of an Array (see
# compare_by_identity_chained.rb): the mode is set on the Hash the box holds.
h = { a: 1 }
p [h][0].compare_by_identity.size
p h.compare_by_identity?
k = +"k"
h[k] = 1
h[+"k"] = 2
p h.size, h[k]
