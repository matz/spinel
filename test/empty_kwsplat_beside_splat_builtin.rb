# An empty `**k` beside a splat passes nothing to a builtin's method: the local's own count of arguments is all it takes.
class D
  def first = "d"
  def center(*) = "c"
  def strftime(*) = "s"
  def index(*) = "i"
end
a = [2]
k = {}
t = [[1, 2, 3], D.new]
p t[0].first(*a, **k)
a = [9, "*"]
k = {}
t = ["abc", D.new]
p t[0].center(*a, **k), t[1].center(*a, **k)
a = ["%Y"]
k = {}
t = [Time.at(0).utc, D.new]
p t[0].strftime(*a, **k)
a = [2]
k = {}
t = [[1, 2, 3], D.new]
p t[0].index(*a, **k)
a = [2]
k = {}
p [1, 2, 3].first(*a, **k)
a = [[3, 4]]
k = {x: 1}
l = [1]
l.push(*a, **k)
p l
k = {}
l.push(*a, **k)
p l
a = ["b"]
k = {}
s = "abc"
p s.sub(*a, **k) { |m| m.upcase }, s.index(*a, **k)
x = nil
p x&.index(*a, **k)
a = [1]
k = {}
begin
  p [1, 2].first(*a, **k, **{})
  k = {x: 1}
  p [1, 2].first(*a, **k)
rescue => e
  p e.class, e.message
end
class H2
  def first(n = 1, k = nil) = [n, k]
end
a = [2]
k = {z: 1}
t = [[1, 2, 3], H2.new]
p t[1].first(*a, **k)
k = {}
p t[1].first(*a, **k), t[0].first(*a, **k)
