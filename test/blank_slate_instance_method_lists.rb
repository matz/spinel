# instance_methods and its public, protected and private forms, with the
# inherited methods, on a class below an explicit `< BasicObject`: its own
# methods and BasicObject's, and Kernel's where the chain includes it (a
# Delegator-shaped class), as CRuby lists them.
class B < BasicObject
  def a = 1
  def b = 2
  protected :b
  def c = 3
  private :c
end
p B.instance_methods.sort
p B.public_instance_methods.sort
p B.protected_instance_methods.sort
p B.private_instance_methods.sort
p B.public_instance_methods(false)

class K < BasicObject
  include ::Kernel
  def a = 1
end
class K2 < K
  def z = 0
end
p K2.instance_methods.include?(:z), K2.instance_methods.include?(:a), K2.instance_methods.include?(:inspect)
p (K.public_instance_methods - ::Object.public_instance_methods).sort
p (::Object.public_instance_methods - K.public_instance_methods).sort
p (K.private_instance_methods - ::Object.private_instance_methods).sort
