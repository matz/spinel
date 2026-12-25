# A Hash a method gathers in its rest and spreads into another method's
# parameter, which stores a key of another kind into it: the caller's Hash
# holds that key, as CRuby's does, through one rest or two, and through the
# dispatcher a def chosen by a run-time condition becomes.
def inner(t, &b) = t.transform_keys!(&b)
def kb(*a, &b) = inner(*a, &b)
h = { a: 1, b: 2 }
p kb(h) { |x| x.to_s }
p h

def put(t) = (t["k"] = 3; t)
def via(*a) = put(*a)
def via2(*a) = via(*a)
g = { a: 1 }
p via(g)
q = { b: 2 }
p via2(q)
p q

if !ARGV.any? then def kc(t, *a, &b) = t.transform_keys!(*a, &b) end
w = { c: 3 }
p kc(w) { |x| x.to_s * 2 }
