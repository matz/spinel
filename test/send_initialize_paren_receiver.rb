# `(stmts; x).send(:initialize, ...)` on an Array, a String or a Hash
# runs the class's initialize again on x, as on x itself, the statements
# once.
b = []
(nil; b).send(:initialize, 2, 7)
p b

c = [1, 2, 3]
x = (puts "ran"; c).send(:initialize, [4])
p c, x.equal?(c)

d = []
(nil; d).send(:initialize, 3) { |i| i * i }
p d

s = +"abc"
(nil; s).send(:initialize, "zz")
p s

h = { a: 1 }
(puts "once"; h).send(:initialize, 5)
p h, h[:b]
