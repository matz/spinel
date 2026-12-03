# Symbol#casecmp? and #casecmp with an operand held in a value of more than
# one type: a Symbol there compares, any other kind answers nil.
s = [:A, 1][0]
p :a.casecmp?(s), :a.casecmp(s)
p :a.casecmp?(:A)
t = :B
u = t
u = nil if ARGV.size > 99
p :b.casecmp?(u), :a.casecmp(u), :c.casecmp(u)
p :a.casecmp?([1, :a][0]), :a.casecmp([1, :a][0])
p :a.casecmp?(["a", :a][0]), :a.casecmp(["a", :a][0])
p :a.casecmp?([nil, :a][0]), :a.casecmp([nil, :a][0])
p :"é".casecmp?([:"É", 1][0])
x = :Zz
p [:zZ, 1].map { |v| x.casecmp?(v) }
p [:zZ, 1].map { |v| x.casecmp(v) }
