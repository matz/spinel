# transform_keys and transform_keys! handed a mapping through a rest's
# splat: the arm of one argument maps the keys, as the call written with
# the mapping does, and the arm of none answers an Enumerator.
def kb(t, *a) = t.transform_keys!(*a)
def kn(t, *a) = t.transform_keys(*a)
h = { a: 1, b: 2 }
p kb(h, { a: "x" })
p h
p kn({ c: 3, d: 4 }, { d: :e })
p kn({ c: 3 }).class
p kb({ f: 5 }, { f: 6, g: 7 })
