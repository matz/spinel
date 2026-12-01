# A bare call no method answers raises naming the self it runs on: a
# superclass's method run by a subclass's instance names the subclass, a
# module's method names its includer, and the top level names main. A call
# with arguments to a name nothing defines raises too.
def t
  p(yield)
rescue StandardError => e
  p [e.class, e.message]
end

class P
  def gz = zz(1)
  def gv = zv
  def gs = self.zs
end
class A < P
end
t { P.new.gz }
t { A.new.gz }
t { A.new.gv }
t { A.new.gs }

module M
  def mg = zq
  def mh = zq(1, 2)
end
class X
  include M
end
class Y
  include M
end
t { X.new.mg }
t { Y.new.mh }

begin
  zz(1)
rescue NoMethodError => e
  p [e.class, e.message]
end
begin
  self.zz
rescue NoMethodError => e
  p [e.class, e.message]
end
begin
  zv
rescue NameError => e
  p [e.class, e.message]
end

# a class under BasicObject: the raise names its instance
class Q < BasicObject
  def g = zz(1)
end
begin
  Q.new.g
rescue NoMethodError => e
  p [e.class, e.message]
end
