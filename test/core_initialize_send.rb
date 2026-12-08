# initialize called again on an Array, a Hash or a String through send
a = [1, 2, 3]
r = a.send(:initialize, 3) { |i| i.to_s }
p r, r.equal?(a)
b = []
p b.send(:initialize, 2, 7), b
c = [1, 2]
p c.send(:initialize, 3)
d = [5, 6]
p d.send(:initialize), d.empty?
e = [1, 2, 3]
p e.send(:initialize, [4, 5]), e

h = { foo: "x", bar: "y" }
p h.default_proc.nil?
h.send(:initialize) { |_, k| k.to_s * 2 }
p h[:a], h.size
g = {}
g.default = 42
p g.send(:initialize, 1).equal?(g), g.default
g.send(:initialize)
p g.default

s = +"some string"
p s.send(:initialize).equal?(s), s
t = +"a"
p t.send(:initialize, "b").equal?(t), t
e2 = Hash.new
p e2.send(:initialize).equal?(e2)
