# A blockless transform_values! or transform_keys! on a Hash that may be nil,
# its receiver a parenthesized sequence, held in a local: the Enumerator's
# each with a block changes the Hash and answers it.
h3 = {"x" => 1}
e3 = (h = h3; h = nil if ARGV.size > 99; h).transform_values!
r = e3.each { |v| v.to_s * 2 }
p r.equal?(h3), h3
k3 = {a: 1}
e4 = (g = k3; g = nil if ARGV.size > 99; g).transform_keys!
r4 = e4.each { |k| k.to_s }
p r4.equal?(k3), k3
