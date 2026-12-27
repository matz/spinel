# A Method of one of Module's queries, taken on a class: K.method(:instance_methods)
class K
  X = 1
  @@b = 5
  def f = 1
  def g(a) = a
  private def pf = 2
  def self.list = method(:instance_methods)
end

class L < K
  def h = 3
end

module Mo
  Y = 2
  def mf = 1
end

m = K.method(:instance_methods)
p m.call(false), m.(false), m[false], [false].map(&m)
p m.call(nil), m.call(*[false]), m.call.include?(:f), m.call(true).include?(:pf)
begin
  m.call(1, 2)
rescue ArgumentError => e
  puts e.message
end
p m.name, m.receiver, m.owner, m.arity
puts m.inspect[/\A[^)]*\)/]
p m.unbind.bind(L).call(false)
p K.list.call(false)
p L.method(:instance_methods).call(false), L.method(:instance_methods).call.include?(:f)
p Mo.method(:instance_methods).call, Mo.method(:constants).call
p K.public_method(:instance_methods).call(false), K.method("instance_methods").to_proc.call(false)
p [K, L].map { |k| k.method(:instance_methods).call(false) }

def own(k) = k.method(:instance_methods).call(false)
p own(K), own(L)

p K.method(:public_instance_methods).call(false)
p K.method(:private_instance_methods).call(false)
p K.method(:protected_instance_methods).call(false)
p [:f, :pf, :zz].map(&K.method(:method_defined?))
p [:f, :pf, :zz].select(&K.method(:private_method_defined?))
p [:X].map(&K.method(:const_get)), K.method(:const_defined?).call(:X)
p K.method(:class_variables).call, K.method(:constants).call
p L.method(:<).call(K), L.method(:<=>).call(K), L.method(:include?).call(Kernel)
p K.method(:included_modules).call
p K.method(:allocate).call.f
p K.method(:instance_variable_set).call(:@z, 7), K.method(:instance_variable_get).call(:@z)

h = { list: K.method(:instance_methods), vars: K.method(:class_variables) }
p h[:list].call(false), h[:vars].call

two = L.method(:instance_methods)
begin
  two.call([], false)
rescue ArgumentError => e
  puts e.message
end
