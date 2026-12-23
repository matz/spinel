# a method of a singleton class goes back to it through define_method
module M; def ex(a, b = 2) = [:m, a, b, self.class]; end
class A; include M; def own = :own; end
a = A.new
mc = a.singleton_class
um = mc.instance_method(:ex)
p um.owner, um.name, um.arity
mc.define_method(:ex) { |*x| [:stub, x] }
p a.ex(1)
mc.undef_method(:ex)
begin; a.ex(1); rescue NoMethodError => e; p e.class; end
mc.define_method(:ex, um)
p a.ex(1)
u2 = mc.instance_method(:own); p u2.owner
mc.define_method(:own2, u2); p a.own2
def a.sing = :sing
u3 = mc.instance_method(:sing)
mc.define_method(:s2, u3); p a.s2
begin; A.define_method(:s3, u3); rescue TypeError => e; p e.message; end
b = A.new
begin; b.singleton_class.define_method(:s3, u3); rescue TypeError => e; p e.message; end
begin; String.define_method(:own, A.instance_method(:own)); rescue TypeError => e; p e.message; end
p a.method(:ex).unbind.bind(a).call(4)
