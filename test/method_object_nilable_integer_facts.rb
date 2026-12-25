# ...its owner, arity and rendering are of the class the value has, and a
# name nil lacks is a NameError where the Method is made.
def t; yield; rescue NameError, TypeError, NotImplementedError => e; puts "#{e.class}: #{e.message}"; end
def f(n) = n.method(:+).owner
def g(n) = n.method(:+).call(1)
def h(n) = n&.method(:to_s)&.call
t { p f(3), g(3), h(3) }
t { p h([1].index(9)) }
t { p g([1].index(9)) }
class Foo
  def initialize(s) = @i = s.index("x")
  def k = @i.method(:nil?).call
  def m = @i.method(:succ)
end
t { p Foo.new("abc").k, Foo.new("abx").k, Foo.new("abx").m.call, Foo.new("abx").m }
t { Foo.new("abc").m }
v = "abc".size
m = v.method(:*)
p m.call(4), m.owner, m.receiver, m.arity, m, m.unbind.class, m.name
p [1, 2, 3].map(&v.method(:+))
p [1, 2].sum(&v.method(:-))
%w[a/b c].each { |s| r = s.rindex("/"); x = r.method(:inspect); p x.call, x.owner, x.arity }
%w[a/b c].each { |s| r = s.rindex("/"); p r.method(:to_i).call }
r = "c".rindex("/")
p r.method(:to_h).call, r.method(:to_a).call, r.method(:&).call(1)
p r.method(:to_s), r.method(:!).call, r.method(:==).call(0)
class Integer; def dbl = self.method(:*).call(2); end
p 4.dbl, 4.method(:dbl).call
w = "a/".index("/")
p w.method(:dbl).call
t { p r.method(:dbl) }
p w.method(:clamp).call(3, 4), w.method(:between?).call(0, 3), w.method(:<=>).call(1)
