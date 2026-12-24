# Hash#transform_keys!, transform_values! and transform_keys called through
# send with a literal name, as the call written out
h = {a: 1, b: 2}
g = h
p h.send(:transform_values!) { |v| v * 2 }
p g
p h.dup.send(:transform_keys!, &:to_s)
p h.send(:transform_keys!) { |k| k.to_s }
p g
p({x: 1, y: 2}.send(:transform_keys, {x: :z}))
p({x: 1}.public_send(:transform_values!) { _1 + 1 })
