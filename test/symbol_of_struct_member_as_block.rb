# A Symbol held by a Struct's member, or by a pair of each_with_index without a
# block, given as a block argument or converted by to_proc.
def m(x, &b) = b.call(x)
Pair = Struct.new(:f, :g)

s = Pair.new(:size, 3)
s.each { |v| p m("ab", &v) unless v == 3 }
s.g = :upcase
s.each { |v| p m("ab", &v), v.to_proc.call("q") }
s[:f] = ->(x) { x * 2 }
s.each { |v| p m("ab", &v) }
v, w = *s
p m("ab", &w)
s.each_pair { |k, x| p [k, m("cd", &x)] }
p s.to_a.map { |x| m("ef", &x) }
Named = Struct.new(:a, keyword_init: true)
Named.new(a: :size).each { |x| p m("ab", &x) }

h = { a: :upcase, b: :size }
p(h.each_with_index.map { |(k, x), i| [i, m("ab", &x), x.to_proc.call("cd")] })
p(h.each_with_index.select { |(k, x), i| m("ab", &x) == 2 })
