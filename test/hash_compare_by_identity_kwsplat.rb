# A lone **h hands an identity-mode Hash's mode on to the **rest it fills,
# as CRuby 4.0.10 does; a literal or more keywords around it do not.
def kw(**o) = o.compare_by_identity?
def kw2(**o) = o
y = { a: 1 }.compare_by_identity
w = { b: 2 }
p kw(**y)
p kw2(**y).compare_by_identity?
p kw(**{ b: 2 })
z = {}.compare_by_identity
z[+"s"] = 1
p({ **z }.compare_by_identity?)
p({ c: 3, **y }.compare_by_identity?)
def kw3(k: 0, **o) = o.compare_by_identity?
p kw3(**y)
p kw(c: 1, **y), kw(**y, c: 1), kw(**w, **y), kw(**y, **w)
def kw4(k:, **o) = o.compare_by_identity?
p kw4(**y, k: 1)
def kw5(*a, **o) = o.compare_by_identity?
p kw5(1, **y)
p kw(**{}.compare_by_identity)
def kws(**o) = [o.compare_by_identity?, o.size]
p kws(**z)
bx = [y, 1][0]
p kw(**bx)
