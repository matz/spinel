s = +"ab"
h = { k: s, f: 7 }
r = h.transform_values { |v| v.to_s }
r[:f] << "@"
p r[:f]
