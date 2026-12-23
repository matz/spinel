class K
end

class B < BasicObject
end

class SubAry < Array
end

o = Object.new
[:frozen?, :to_s, :==, :equal?, :puts, :initialize, :method_missing, :respond_to_missing?, :initialize_copy].each do |m|
  p [m, o.method(m).owner, K.instance_method(m).owner]
end

p [:clamp, 1.method(:clamp).owner, Integer.instance_method(:clamp).owner]
p [:push, SubAry.new.method(:push).owner, SubAry.instance_method(:push).owner]

m = K.instance_method(:frozen?).bind(o)
p [:bind_k, m.class, m.owner, m.call]

m2 = SubAry.instance_method(:push).bind([])
p [:bind_ary, m2.owner, m2.call(1)]

begin
  K.public_instance_method(:puts)
rescue NameError => e
  p [:pub_puts, e.class]
end

begin
  B.instance_method(:puts)
rescue NameError => e
  p [:basic_puts, e.class]
end

p [:basic_init, B.instance_method(:initialize).owner]
