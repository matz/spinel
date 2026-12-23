# A class value's instance_methods lists the methods of a class whose
# method_missing a Method captures (respond_to_missing?), not the helpers
# the capture is made of
class C
  def c = 4
end
class D
  def method_missing(name, *args) = name == :foo ? 1 : super
  def respond_to_missing?(name, priv = false) = name == :foo || super
end
p D.new.method(:foo).call
k = [C, D][1]
p k.instance_methods(false).sort
p k.public_instance_methods(false).sort
p k.private_instance_methods(false).sort
p k.instance_methods.include?(:foo)
p k.instance_methods.size == D.instance_methods.size
p k.method_defined?(:foo)
k = [D, C][1]
p k.instance_methods(false)
