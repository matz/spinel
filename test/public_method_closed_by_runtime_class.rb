# public_method of a private or protected method on a value of several
# classes, on one that may be nil, and on self or a variable whose object may
# be of a subclass: CRuby's NameError, naming the object's class, where the
# capture returned the Method (or named the superclass, or raised for a
# subclass that made the method public).
class A; def pub = 1; private def priv = 2; protected def prot = 3; end
class B; def pub = 1; def priv = 2; end
[A.new, B.new].each do |o|
  begin; p o.public_method(:priv).call; rescue NameError => e; puts e.class, e.message[0, 40]; end
  begin; p o.public_method(:pub).call; rescue NameError => e; puts e.class; end
end
x = [A.new, nil][0]
begin; p x.public_method(:prot).call; rescue NameError => e; puts e.class; end
class A2 < A; public :priv; end
class A3 < A; end
[A2.new, A3.new, B.new].each do |o|
  begin; p o.public_method(:priv).call; rescue NameError => e; puts e.class, e.message, e.name.inspect; end
  begin; p o.method(:priv).call; rescue NameError => e; puts e.class; end
end
class A
  def cap = public_method(:priv)
  def cap2 = public_method(:pub)
  def cap3 = method(:priv)
end
begin; p A.new.cap.call; rescue NameError => e; puts e.class, e.message; end
p A.new.cap2.call, A.new.cap3.call
def mk(f) = f ? A.new : nil
y = mk(true)
begin; p y.public_method(:priv).call; rescue NameError => e; puts e.class, e.message; end
begin; p y.public_method(:pub).call; rescue NameError => e; puts e.class, e.message; end
z = mk(false)
begin; p z.public_method(:priv); rescue NameError => e; puts e.class, e.message; end
class Q; def pub = 1; private def priv = 2; protected def prot = 3
  def cap = self.public_method(:priv)
  def capb = public_method(:priv)
  def capc = public_method(:prot)
end
class Q2 < Q; public :priv; end
class Q3 < Q; end
[Q, Q2, Q3].each do |k|
  begin; p k.new.cap.call; rescue NameError => e; puts e.class, e.message; end
  begin; p k.new.capb.call; rescue NameError => e; puts e.class, e.message; end
  begin; p k.new.capc.call; rescue NameError => e; puts e.class, e.message; end
end
