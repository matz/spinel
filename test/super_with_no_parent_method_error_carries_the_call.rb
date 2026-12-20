# A super that reaches no method raises a NoMethodError carrying the call:
# the method's name, the arguments the super passes and self as receiver.
class B
  def zz(a, k: 0) = super
  def yy(*a, **k) = super
  def xx(a) = super(a, 2)
  def vv = super()
  def uu(a, *r) = super(*r, a)
  def a1(...) = super
  def a2(...) = super(...)
  def a3(x, ...) = super
  def a4(x, ...) = super(...)
  def a5(*, **) = super
  def a7(a, k: 1) = super(a, k: k, j: 2)
  def self.cz(a, k: 0) = super
  def self.cx(a) = super(a, 2)
  def self.cw(...) = super
end

def t
  yield
rescue NoMethodError => e
  p [e.name, e.args, e.message, e.receiver.class]
end

t { B.new.zz(1, k: 3) }
t { B.new.zz(5) }
t { B.new.yy(1, k: 3) }
t { B.new.xx(1) }
t { B.new.vv }
t { B.new.uu(1, 2, 3) }
t { B.new.a1(1, 2, k: 3) }
t { B.new.a2(1, 2, k: 3) }
t { B.new.a3(1, 2, k: 3) }
t { B.new.a4(1, 2, k: 3) }
t { B.new.a5(1, 2, k: 3) }
t { B.new.a7(1) }
t { B.cz(1, k: 3) }
t { B.cx(1) }
t { B.cw(1, flag: 7) }

module M
  def mm(x) = super
end
class C
  include M
end
t { C.new.mm(4) }

class String
  def shout(n) = super
end
begin
  "hi".shout(2)
rescue NoMethodError => e
  p [e.name, e.args, e.receiver]
end

class Module
  def qq(...) = super
end
module A; end
t { A.qq(2) }

# the arguments are evaluated before the raise
$s = []
class D
  def side = super($s << 1)
end
t { D.new.side }
p $s

# an empty `**` passes nothing; the arguments run in their order
class EmptyKw
  def g(**kw)
    super(**kw)
  end
  def h(a, **kw)
    super(a, **kw)
  end
  def order
    super(puts("first"), k: puts("second"))
  end
end
[[:g], [:h, 1], [:order]].each do |m, *a|
  begin
    EmptyKw.new.send(m, *a)
  rescue NoMethodError => e
    p e.args
  end
end

# an anonymous rest passed on whole
class AnonRestSuper
  def m(*) = super(*)
end
begin
  AnonRestSuper.new.m(1, 2)
rescue NoMethodError => e
  p e.args
end

# a class method's block argument runs ahead of the raise
class BlockArgSuper
  def self.k = super(1, &(puts "block arg"; nil))
end
begin
  BlockArgSuper.k
rescue NoMethodError => e
  p e.args
end
