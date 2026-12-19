h = {a: 1, b: 2, c: 3}
h.transform_keys!.each { |k| p h.keys; k }
7.times { h.transform_keys!.each { |k| k } }
p h
p h.transform_keys!.each { |k| break :stop if k == :b; :x }
p h
