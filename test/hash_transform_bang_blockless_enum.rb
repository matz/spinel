# transform_keys! and transform_values! with no block answer an Enumerator
# over the Hash, whose each with a block changes the Hash in place, as
# CRuby's does (they raised NotImplementedError).

h = {a: 1, b: 2}
e = h.transform_keys!
p e.class
p e.size
p e.each { |k| k.to_s }
p h

h2 = {a: 1, b: 2}
e2 = h2.transform_values!
p e2.each { |v| v * 10 }
p h2

h3 = {"x" => 1}
e3 = h3.transform_values!
r = e3.each { |v| v.to_s * 2 }
p r.equal?(h3), h3
