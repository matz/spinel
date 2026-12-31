# The instance variables of h go with `**h` into a Proc's `**k`, and stay behind where h is empty and a Method, a composed
# Proc or a curry is between.
none = {}
none = { a: 1 } if ARGV[5]
none.instance_variable_set(:@n, 1)
h = { a: 1, b: 2 }
h.instance_variable_set(:@h, 1)
class A
  def rest(**k) = k.instance_variables
  def named(a: 0, **k) = k.instance_variables
  def last(**k) = yield(**k)
  def way(x) = tap { return rest(**x) }
end
class S < A
  def initialize(**k)
    @k = k
    super()
  end
  def k = @k.instance_variables
end
def id(x) = x
f = proc { |**k| k.instance_variables } >> proc { |v| v }
g = proc { |v| v } << proc { |*, **k| k.instance_variables }
nms = %i[rest named]
[none, h].each do |x|
  a = A.new
  p f.call(**x), g.call(1, **x), f[**x]
  nms.each { |n| p a.send(n, **x), a.public_send(n, **x), a.__send__(n, **x), a.method(n).call(**x) }
  p a.last(**x) { |**k| k.instance_variables }
  p id(a.last(**x) { |**k| a.rest(**k) })
  p a.way(x), S.new(**x).k
  p proc { |*a, **k| [a, k.instance_variables] }.curry[**x]
  p [[1, x]].map { |i, j| a.rest(**j) }
  p a.instance_exec(1, **x) { |y, **k| [y, k.instance_variables, rest(**x)] }
  2.times { p a.rest(**x.merge({})) }
  y = x
  p a.rest(**(y.frozen? ? y : y))
  p a&.named(**x)
end
r = nil
500.times { |i| r = f.call(**none); q = proc { |**k| k }.call(**h); r = q.instance_variables if i == 499 }
p r
p none.instance_variables, h.instance_variables, none, h
