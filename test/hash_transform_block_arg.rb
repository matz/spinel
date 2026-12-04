# Hash#transform_keys and transform_values handed a block as `&b` (a
# method's own, maybe none, or a Proc): with one they call it with each key
# (value), keys a mapping leaves out included; with none they answer an
# Enumerator, or with a mapping keep the keys it leaves out.

h = {1 => 2, 3 => 4}
def tk(t, &b) = t.transform_keys(&b)
p tk(h).class
p(tk(h) { |x| x * 10 })
def tk_map(t, m, &b) = t.transform_keys(m, &b)
p tk_map(h, {1 => :a})
p(tk_map(h, {1 => :a}) { |x| x * 10 })
def tv(t, &b) = t.transform_values(&b)
p tv(h).class
p(tv(h) { |x| x * 10 })
def tkb(t, &b) = t.transform_keys!(&b)
p(tkb(h.dup) { |x| x + 1 })
def tvb(t, &b) = t.transform_values!(&b)
p(tvb(h.dup) { |x| -x })
pr = proc { |x| x.to_s }
p h.transform_keys(&pr)
p h.transform_values(&pr)
p h.transform_keys({3 => :c}, &pr)
