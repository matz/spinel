require_relative "ifnone"
h = {a: 1}
p HashDefault.set(h, 5).equal?(h), h[:zz], h[:a], h.size
v = ["default"]
p HashDefault.macro(h, v).equal?(h), h[:zz].equal?(v)
h2 = Hash.new(7)
p h2[:z]
HashDefault.set(h2, false)
p h2[:z]
HashDefault.set(h2, nil)
p h2[:z]
HashDefault.set(h.freeze, 6)
p h[:zz]
