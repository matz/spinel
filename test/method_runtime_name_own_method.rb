# `x.method(name)`, x of several classes and the name the run's, where a class
# has a `method` of its own: its instances call that, any other value answers a Method.
class Req
  def method(n = :none) = "GET #{n}"
  def other = 1
end
class Resp
  def append(x) = "a#{x}"
  def to_s = "resp"
end
def pick(l, i) = (puts "recv"; l[i])
def nm(s) = (puts "arg"; s.to_sym)
l = [Resp.new, "str", Req.new, [3, 4]]
n = ARGV.size
# (one place asks for them all: each such call is some hundred arms of C)
def ask(l, i, s) = pick(l, i).method(nm(s))
p ask(l, n, "append").call(1)
p ask(l, n + 2, "append")
p ask(l, n + 2, "zork")
p ask(l, n + 1, "upcase").call
l.each_index { |i| p ask(l, i, "to_s").then { |m| m.is_a?(String) ? m : m.call } }
%w[append zork].each do |s|
  begin
    p ask(l, n, s).arity
  rescue NameError => e
    puts e.message
  end
end
p :upcase

# a safe navigation, public_method, and a call in a method or a block
class Req2
  def method(n = :none) = "GET #{n}"
  def other(x) = "o#{x}"
end
class Resp2
  def append(x) = "a#{x}"
end
l = [Resp2.new, nil, Req2.new]
n = ARGV.size
s = (ARGV[1] || "append").to_sym
o = (ARGV[2] || "other").to_sym
p l[n + 1]&.method(s)
[[n + 2, o], [n, s]].each { |i, m| p l[i].public_method(m).call(4) }
class Resp2
  def via(x, m) = x.method(m)
  def me(m) = method(m)
end
p l[n].via(l[n], s).call(6)
p l[n].via(l[n + 2], s)
p l[n].me(s).call(7)
[1, 2].each { |i| p l[n].via(l[n], s).call(i) }
p l[n + 2].public_method(:other).call(8)
p l[n].public_method(:append).call(9)
