# instance_methods and its visibility forms on a class below BasicObject:
# its chain and BasicObject's own methods, none of Object's or Kernel's.
class B < BasicObject
  def a = 1
  protected def pr = 2
  private def pv = 3
end
class C < B
  def c = 4
end
p B.instance_methods.include?(:a)
p B.instance_methods.sort
p B.public_instance_methods.sort
p B.protected_instance_methods.sort
p B.private_instance_methods.sort
p C.instance_methods(true).sort
p C.private_instance_methods.sort
module Extra
  def extra = :cheese
  protected def extra_protected = 1
  private def extra_private = 2
end
class D < BasicObject
  include ::Extra
  include ::Comparable
  def <=>(o) = 0
  def method_missing(name, *args) = super
  def respond_to_missing?(name, priv = false) = false
end
p D.instance_methods.sort
p D.public_instance_methods(true).sort
p D.protected_instance_methods.sort
p D.private_instance_methods.sort
p D.instance_methods(false).sort
k = [C, D][1]
p k.instance_methods.size
