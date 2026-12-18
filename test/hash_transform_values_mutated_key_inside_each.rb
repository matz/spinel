k = [1]
h = {k => 1}
h.each { h.transform_values! { |v, unused| k << 2; v + 10 } }
p h.values
