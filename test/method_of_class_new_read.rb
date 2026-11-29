# A Method of a class's `new` that the program does not define (Class#new)
# has no compiled function to bind, but one that is only read runs
# nothing: its name and class answer as in CRuby, kept in a local or not,
# compared, unbound, stored in a Hash or an Array, and one never read
# compiles too, as does one handed between locals that read nothing, or
# composed into a proc that is only read. A Method of a class made at run
# time answers its class the same way.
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
def mk = Class.new { def hi = 1 }
k = mk
m2 = k.method(:new)
p m2.class
p m2.name
