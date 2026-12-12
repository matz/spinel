# respond_to? with a nil or false include_all, and a module's public method
# in front of a superclass's private one.

class P
  private def sec = 1
  def pub = 2
  protected def prot = 3
end
o = P.new
p o.respond_to?(:sec, nil), o.respond_to?(:sec, false), o.respond_to?(:sec, true)
p o.respond_to?(:pub, nil), o.respond_to?(:prot, nil)
p 1.respond_to?(:puts, nil), 1.respond_to?(:puts, true), 1.respond_to?(:to_s, nil)
p "s".respond_to?(:puts, nil), nil.respond_to?(:puts, nil)
p P.respond_to?(:new, nil), P.respond_to?(:puts, nil)
vals = [P.new, 1, "s", nil, :a, 2.5, [1], { a: 1 }, P]
p vals.map { |x| x.respond_to?(:puts, nil) }
p vals.map { |x| x.respond_to?(:sec, nil) }
p vals.map { |x| x.respond_to?(:to_s, nil) }
flag = nil
p vals.map { |x| x.respond_to?(:sec, flag) }
flag = true
p vals.map { |x| x.respond_to?(:sec, flag) }

class A; private def m = 1; end
module Pub; def m = 2; end
class B < A; include Pub; end
p B.new.respond_to?(:m), B.new.m
class Base; private; def foo = []; end
module M; def foo = [:pub]; end
class Sub < Base; include M; end
p Sub.new.respond_to?(:foo)
objs = [Sub.new, B.new]
p objs.map { |x| x.respond_to?(:m) }, objs.map { |x| x.respond_to?(:foo) }
class Plain < A; end
p Plain.new.respond_to?(:m)
module Priv; private def m = 3; end
class B2 < A; include Priv; end
p B2.new.respond_to?(:m)
