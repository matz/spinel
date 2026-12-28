# A Symbol that reaches a block argument or to_proc through a value the program
# takes apart: a block's destructured parameters, a lambda's, a multiple
# assignment's targets, and an element of a nested container.
def m(x, &b) = b.call(x)
def both(v) = [m("ab", &v), v.to_proc.call("cd")]
H = { a: :upcase, b: :size }

H.each { |k, v| p [k, m("ab", &v), v.to_proc.call("cd")] }
[[1, :upcase], [2, :size]].each { |k, v| p [k, m("ab", &v), v.to_proc.call("cd")] }
H.each_with_object([]) { |(k, v), o| o << k; p m("ab", &v), v.to_proc.call("cd") }
p(H.map { |k, v| [m("ab", &v), v.to_proc.call("cd")] })
H.each_with_index { |(k, v), i| p [i, m("ab", &v), v.to_proc.call("cd")] }
p(H.inject([]) { |s, (k, v)| s + [m("ab", &v), v.to_proc.call("cd")] })
H.each_value { |v| p m("ab", &v), v.to_proc.call("cd") }
{ upcase: 1, size: 2 }.each_key { |k| p m("ab", &k), k.to_proc.call("cd") }
{ upcase: 1, size: 2 }.select { |k| p m("ab", &k); true }
[1, 2].zip([:upcase, :size]).each { |n, v| p m("ab", &v), v.to_proc.call("cd") }
[[1, [2, :size]]].each { |a, (b, v)| p m("ab", &v), v.to_proc.call("cd") }
[[1, 2, :size]].each { |*r, v| p r, m("ab", &v), v.to_proc.call("cd") }
[[1], [2, :size]].each { |k, v = :upcase| p m("ab", &v), v.to_proc.call("cd") }
[:upcase, :size].each { v = it; p m("ab", &v), v.to_proc.call("cd") }
H.each { v = _2; p m("ab", &v), v.to_proc.call("cd") }
for k, v in H
  p [k, m("ab", &v), v.to_proc.call("cd")]
end

# containers built by stores
h = {}
h[:a] = :upcase
h["b"] = "size".to_sym
h.each { |k, v| p [k, m("ab", &v)] }
pairs = []
pairs << [1, :upcase]
pairs.push([2, :size])
pairs.each { |n, v| p [n, m("ab", &v)] }

# multiple assignment
k, v = [[1, :size]][0]
p k, m("ab", &v), v.to_proc.call("cd")
queue = [:upcase, :size]
while (s = queue.shift)
  p m("ab", &s)
end
nested = [[1, [2, :size]]]
w = nested[0][1][1]
p m("ab", &w)
x = { a: { b: :size } }.dig(:a, :b)
p m("ab", &x)

# a lambda's and a yielding method's parameters
f = lambda { |ss| y = ss[0]; p y.to_proc.call("ef"), m("ab", &y) }
f.call([:upcase])
g = ->(syms) { syms.each { |q| p m("ab", &q) } }
g.([:upcase, :size])
def pair = yield([1, :size])
pair { |n, q| p n, m("ab", &q), q.to_proc.call("cd") }

# what is no Symbol is handed on as it was
{ a: :size, b: ->(z) { z * 2 }, c: "ab".method(:+) }.each { |n, q| p [n, m("yz", &q)] }
{ a: 1 }.each do |n, q|
  m("ab", &q)
rescue TypeError => e
  puts e.message
end
