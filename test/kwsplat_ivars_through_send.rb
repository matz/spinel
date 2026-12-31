# The instance variables of h go with `**h` through send, a forwarder and a yield. A method that CRuby writes in C
# (public_send, instance_exec) drops an empty h, so there the `**k` is a new Hash.
def show(name, k) = puts("#{name}| #{k.class} #{k} #{k.instance_variables}")
none = {}
none = { a: 1 } if ARGV[5]
none.instance_variable_set(:@n, 1)
h = { a: 1, b: 2 }
h.instance_variable_set(:@h, 1)
class A
  attr_reader :k
  def rest(**k) = k
  def two(x, a: 0, **k) = k
  define_method(:dm) { |**k| k }
  define_method(:dm2) { |x, a: 0, **k| k }
  def self.make(**k) = k
  def [](**k) = k
  alias rest2 rest
end
class M
  def method_missing(n, *a, **k) = k
  def respond_to_missing?(*) = true
end
class Fwd
  def initialize(t) = @t = t
  def rest(...) = @t.rest(...)
  def two(*a, **k, &b) = @t.two(*a, **k, &b)
  def any(m, *a, **k) = @t.send(m, *a, **k)
  def any2(m, *a, **k) = @t.public_send(m, *a, **k)
end
a = A.new
[none, h].each_with_index do |x, i|
  show("ps #{i}", a.public_send(:rest, **x))
  show("ps2 #{i}", a.public_send(:two, 1, **x))
  show("__send__ #{i}", a.__send__(:rest, **x))
  show("dm #{i}", a.dm(**x))
  show("dm2 #{i}", a.dm2(1, **x))
  show("make #{i}", A.make(**x))
  show("index #{i}", a[**x]) if i > 5
  show("alias #{i}", a.rest2(**x))
  show("mm #{i}", M.new.foo(**x))
  show("mm2 #{i}", M.new.foo(1, **x))
  show("cexec #{i}", A.class_exec(**x) { |**k| k })
  f = Fwd.new(a)
  show("fwd rest #{i}", f.rest(**x))
  show("fwd two #{i}", f.two(1, **x))
  show("fwd any #{i}", f.any(:rest, **x))
  show("fwd any2 #{i}", f.any2(:rest, **x))
end
def yk(x) = instance_exec(**x) { |**k| yk2(x) { |**j| [k, j] } }
def yk2(x) = yield(**x)
def yk3(x)
  instance_exec(**x) { |**k| yield(**x) }
end
[none, h].each_with_index do |x, i|
  p yk(x).map(&:instance_variables)
  show("yk3 #{i}", yk3(x) { |**k| k })
  pr = proc { |y = 7, **k| [y, k.instance_variables] }
  p pr[**x], pr.(1, **x), pr.yield(**x)
end
def body_yield(**k)
  yield
end
body_yield(**none) { |**k| show("own", k) }
