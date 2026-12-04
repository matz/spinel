# Hash#first, take and drop leave a block unused, given as `&b` (a Proc, or
# a method's own) or written out: the call answers as without one.

h = {1 => 2, 3 => 4}
pr = proc { |x| raise "not called" }
p h.first(&pr)
p h.first(1, &pr)
p h.take(1, &pr)
p h.drop(1, &pr)
p(h.first { |x| raise "not called" })

def fst(t, &b) = t.first(&b)
def fst_n(t, n, &b) = t.first(n, &b)
p fst(h)
p(fst(h) { |x| raise "not called" })
p(fst_n(h, 2) { |x| raise "not called" })
p fst({})

def fwd_first(t, *a, &b) = t.first(*a, &b)
p(fwd_first(h) { |x| raise "not called" })
p(fwd_first(h, 1) { |x| raise "not called" })
