# An empty Hash literal passed to a callable held in a boxed slot is a Hash
# the callee may read and fill.
l = ->(hash, key) { [hash, key] }
r = [l, 1][0]
p r.call({}, 2)
p r.({}, 3)
p r[{}, 4]
f = [->(acc) { acc["k"] = 1; acc }, "s"][0]
p f.call({})
