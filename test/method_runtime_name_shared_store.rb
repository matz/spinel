# Calls of a run-time name share the wrapper of its Method: each still widens the arrays its own receiver holds,
# and hands on its own arguments and block.
class Req
  def path = "/"
end
m = (ARGV[0] || "map!").to_sym
a = (ARGV[1] || "push").to_sym
f = (ARGV[2] || "fill").to_sym
r1 = [[1, 2], [3]]
r2 = [[4, 5], [6]]
r3 = [["a"], ["b"]]
[r1, r2].each { |rows| rows.each { |r| r.size } }
r1.each { |r| k = r.method(m); k.call(&:to_s) }
r2.each { |r| k = r.method(m); k.call { |x| x.to_f / 2 } }
r3.each { |r| k = r.method(m); k.call(&:to_sym) }
p r1, r2, r3
s1 = [[1, 2], [3]]
s2 = [[4, 5], [6]]
s1.each { |r| r.method(a).call("s") }
s2.each { |r| r.method(a).call(:t) }
p s1, s2
def one(o, n, *x) = o.send(n, *x)
def two(o, n, *x) = o.method(n).call(*x)
t1 = [7, 8]
t2 = [9, 10]
t3 = [1.5]
one(t1, a, "x")
two(t2, a, nil)
two(t3, a, [1])
p t1, t2, t3
u1 = [1, 2]
u2 = [3, 4]
one(u1, f, "z")
two(u2, f, :y)
p u1, u2
one(Req.new, (ARGV[3] || "path").to_sym)
