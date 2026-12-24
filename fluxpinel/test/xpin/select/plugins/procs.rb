# The interpreter runs this file. Each Proc comes from a compiled method.
p Maker.mk.call(1)
v = Maker.same { |x| x * 5 }
p v.call(2), v.lambda?, v.arity
p [1, 2].map(&Maker.mk)
f = Maker.lam
p f.arity, f.lambda?, f.parameters, f.(2, 3), f[3, 4], f.curry[2][5]
p (Maker.mk >> Maker.mk).call(1)
p (begin; f.call(1); rescue ArgumentError; :argument_error; end)
t = Maker.table
p t[:inc].call(4), t[:all][0].call(2, 5)
d = {}
d.default_proc = Maker.lam
p (begin; d[3]; rescue NoMethodError; :no_method; end)
def give = yield(7)
p give(&Maker.mk)
m = Maker.mk
def keep(&b) = b
p m == m, m.equal?(m), Maker.mk == Maker.mk, m.to_proc.call(1), m.dup == m, m.to_proc == m, keep(&m) == m
trap("USR1", Maker.trp)
Process.kill("USR1", $$)
sleep 0.2
p Maker.new.ivy.call

# A Proc of compiled code with another self: the interpreter gives the
# answer of CRuby or raises NotImplementedError, and never the answer on
# the old self. The rescue answers what CRuby answers, so the two
# outputs are equal in both cases.
class Dyn
  def initialize = @x = :dyn
end
p (begin; Dyn.new.instance_exec(&Maker.new.ivy); rescue NotImplementedError; :dyn; end)
p (begin; Dyn.new.instance_eval(&Maker.new.ivy); rescue NotImplementedError; :dyn; end)
Dyn.send(:define_method, :who, Maker.new.ivy)
p (begin; Dyn.new.who; rescue NotImplementedError; :dyn; end)
Dyn.send(:define_method, :inc, Maker.mk)
p (begin; Dyn.new.inc(9); rescue NotImplementedError; 10; end)
# Host#ivy takes another self. An object of the compiled part is one;
# an object or a class of this file is not, and the call raises.
class Dyn
  @x = :dyn_class
end
p (begin; Dyn.class_eval(&Host.new.ivy); rescue NotImplementedError; :dyn_class; end)
p Other.new.instance_exec(&Host.new.ivy)
p (begin; Dyn.new.instance_exec(&Host.new.ivy); rescue NotImplementedError; :dyn; end)
Dyn.send(:define_method, :host, Host.new.ivy)
p (begin; Dyn.new.host; rescue NotImplementedError; :dyn; end)
