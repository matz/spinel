# A Hash passed as the last positional argument of a method a method
# body's define_method made of a Proc value stays positional; keywords
# bind the Proc's keyword parameters. A define_method block in a method
# body may take `**k`, which binds only keywords.
PR = proc { |*a, **k| [a, k] }
PL = lambda { |a, k: 1| [a, k] }
PH = lambda { |h| h }
class A
  define_method(:m, PR)
  define_method(:l, PL)
  define_method(:h, PH)
  def self.mkm(pr) = define_method(:dm, pr)
  def self.mkl(pr) = define_method(:dl, pr)
  def self.mkh(pr) = define_method(:dh, pr)
end
A.mkm(PR)
A.mkl(PL)
A.mkh(PH)
a = A.new
p a.m({x: 1}), a.m(x: 1), a.m(1, {x: 1})
p a.l({x: 1}), a.l(2, k: 3)
p a.h({x: 1}), a.h(x: 1)
p a.dm({x: 1}), a.dm(x: 1), a.dm(1, {x: 1})
p a.dl({x: 1}), a.dl(2, k: 3)
p a.dh({x: 1}), a.dh(x: 1)
begin; p a.dl(2, {k: 3}); rescue ArgumentError => e; p e.message; end
begin; p a.l(2, {k: 3}); rescue ArgumentError => e; p e.message; end
class A2
  def z(*a, **k) = [:old, a, k]
  def self.mk
    v = 3
    define_method(:z) { |*a, **k, &b| [a, k, v, b&.call] }
  end
end
a = A2.new
p a.z(1, x: 2)
A2.mk
p a.z(1, x: 2), a.z({x: 1}), a.z(1, {x: 1}), a.z { 9 }
p a.send(:z, 1, y: 2), a.public_send(:z, {y: 2})
h = {q: 1}
p a.z(**h), a.z(h)
class B
  def self.mk2 = define_method(:w) { |q = 0, **k| [q, k] }
end
b = B.new
begin; b.w(1); rescue NoMethodError => e; p e.class; end
B.mk2
p b.w(1), b.w(1, k: 4), b.w({k: 4}), b.w(k: 4)
