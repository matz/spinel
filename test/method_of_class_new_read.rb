# A Method of a class's `new` that the program does not define (Class#new)
# has no compiled function to bind, but one that is only read runs
# nothing: its name and class answer as in CRuby, kept in a local or not,
# compared, unbound, stored in a Hash or an Array (a literal, `<<`, `push`,
# `[]=`, `store`) or in an object's ivar by name, printed, and one never
# read compiles too, as does one handed between locals that read nothing,
# composed into a proc that is only read, or handed to a method (by a
# call or a super, a bare one's by each parameter's kind) that only reads
# or returns it, also when forwarded by `(...)`, a rest or a keyword
# rest, or that reads the rest or keyword rest it lands in. A Method of a
# class made at run time answers its class the same way.
class K
  def initialize(a = 1) = @a = a
end
m = K.method(:new)
p m.name
p m.class
unused = K.method(:new)
p K.method(:new).name
p K.method(:new) == K.method(:new), m.unbind.class, m.unbind.name
h = { k: K.method(:new) }
a = [K.method(:new)]
$m = K.method(:new)
p h.size, h[:k].class, a.size, $m.name
c = K.method(:new)
x = c
c = x
n = K.method(:new)
p((n >> ->(o) { o }).arity, (n << ->(o) { o }).class)
b = []
b << K.method(:new)
b.push(K.method(:new))
g = {}
g[:k] = K.method(:new)
g.store(:s, K.method(:new))
p b.size, g.size, (->(o) { o } >> K.method(:new)).class
def keep(x) = x
def show(f) = f.name
keep(K.method(:new))
p show(K.method(:new)), keep(K.method(:new)).name
puts K.method(:new).name
o = Object.new
o.instance_variable_set(:@m, K.method(:new))
p o.instance_variables
class P
  def f(x) = x.name
end
class Q < P
  def f(x) = super
end
class R < P
  def f(x) = super(x)
end
p Q.new.f(K.method(:new)), R.new.f(K.method(:new))
class P2
  def go(*r) = r.size
  def kw(f:) = f.name
  def ko(**o) = o.size
  def op(a, b = 2) = b.name
end
class Q2 < P2
  def go(*r) = super
  def kw(f:) = super
  def ko(**o) = super
  def op(a, b = 2) = super
end
q2 = Q2.new
p q2.go(K.method(:new)), q2.kw(f: K.method(:new)), q2.ko(f: K.method(:new)), q2.op(1, K.method(:new))
def fw(...) = show(...)
def rest(*r) = show(*r)
def named(f:) = f.name
def kw(**o) = named(**o)
def fkw(...) = named(...)
fw(K.method(:new))
p fw(K.method(:new)), rest(K.method(:new)), kw(f: K.method(:new)), fkw(f: K.method(:new))
def first(*r) = r[0].name
def opt(**o) = o[:f].name
def copy(*r)
  c = r
  c.first.name
end
p first(K.method(:new)), opt(f: K.method(:new)), copy(K.method(:new))
def mk = Class.new { def hi = 1 }
k = mk
m2 = k.method(:new)
p m2.class
p m2.name
