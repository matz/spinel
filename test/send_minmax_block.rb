# `r.send(:max, n) { cmp }`: the send is retargeted to max(n) after the
# load stage lowered the written max(n) { } calls to a sort, so the call
# reached the emitter, which has no block form, and raised NoMethodError
a = [3, 1, 2]
z = [2]
p(a.__send__(:max, *z) { |x, y| x <=> y })
p(a.send(:max, 1) { |x, y| x <=> y })
p(a.public_send(:min, 2) { |x, y| x <=> y })
p(a.__send__(:min, *z) { |x, y| y <=> x })
p(a.send(:max) { |x, y| x <=> y })
p(a.send(:min) { |x, y| x <=> y })
def f(a, z) = a.__send__(:max, *z) { |x, y| x <=> y }
p f([1, 2], [1])
p((1..4).send(:max, 2) { |x, y| x <=> y })
cmp = proc { |x, y| y <=> x }
p a.send(:max, 2, &cmp)
