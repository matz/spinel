# to_enum / enum_for naming map or a selecting method, stored in a local
# and then walked with a block
e = [3, 4].to_enum(:map)
p e.each { |x| x * 2 }
f = [3, 4].enum_for(:select)
p f.each { |x| x > 3 }
g = { a: 1 }.to_enum(:collect)
p g.each { |k, v| [k, v * 2] }
h = (1..3).enum_for(:reject)
p h.each(&:odd?)
