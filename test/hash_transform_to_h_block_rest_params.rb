# Hash#transform_keys, #transform_values (and their bang forms) yield one
# value and #to_h yields the key and the value as two: a block that takes a
# rest parameter, or a rest beside a leading one, binds them as CRuby's
# block does.
h = {a: 1, b: "x"}
p h.transform_keys { |*a| a.inspect }
p h.transform_values { |*a| a }
p h.transform_keys { |k, *r| [k, r] }
p h.transform_values { |v, *r| [v, r] }
p h.to_h { |*a| [a.inspect, 1] }
p h.to_h { |k, *r| [k, r] }
p h.to_h { |k, v = 5| [k, v] }
g = {a: 1, b: "x"}
p g.transform_keys! { |*a| a.inspect }
p g.transform_values! { |*a| a.size }
def fwd(h, &blk) = h.transform_keys! { |*a| blk.call(*a) }
p fwd({a: 1, b: "x"}) { |k| k.to_s }
