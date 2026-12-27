# The names a boxed receiver's arms take are the program's, spelled or
# joined, and not those the compiler's own calls of a method_missing name.
class Req
  def method(n = 1) = "GET"
end
class Resp
  def append(x) = "a#{x}"
end
class Proxy
  def initialize(t) = @t = t
  def method_missing(m, *a, &b) = @t.send(m, *a, &b)
  def respond_to_missing?(m, p = false) = true
end
def go(x, m, *a, &b) = x.send(m, *a, &b)
l = [Resp.new, "str", 3, [3, 1, 2], {a: 1}, nil, :s, Req.new, Proxy.new([3])]
n = ARGV.size
p go(l[n], (ARGV[0] || "append").to_sym, 1)
p go(l[n + 1], (ARGV[0] || "size").to_sym)
p go(l[n + 8], (ARGV[0] || "size").to_sym)
p go(l[n + 7], :method)
p go(l[n], :method, :append).call(3)
p l[n + 3].method(%i[sort max][n]).call
p l[n + 3].method(%w[sort max][n + 1]).call
p l[n + 1].method("up" + "case").call
