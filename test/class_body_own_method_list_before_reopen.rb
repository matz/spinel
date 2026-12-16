# A class's own instance-method list made in its class body or in a
# class_eval block, on self written so or receiverless, lists the methods
# defined where it runs: not those of a later reopening

class K
  p instance_methods(false)
  def a = 1
  p instance_methods(false)
  p private_instance_methods(false)
  p protected_instance_methods(false)
end
class A
  def x = 1
  p self.instance_methods(false)
end
class B < A
  def y = 2
  p instance_methods(false)
  p public_instance_methods(false)
end
class A
  def z = 3
end
class K
  p instance_methods(false).sort
  private
  def pv = 0
  p private_instance_methods(false)
end
class K
  def d = 4
  protected def pr = 5
  p protected_instance_methods(false)
end
p K.instance_methods(false).sort
p B.instance_methods(false).sort
p A.instance_methods(false).sort
K.class_eval do
  def ce = 1
  puts "class_eval"
  p instance_methods(false).sort
  p self.instance_methods(false).sort
end
class K
  class_eval do
    def ce2 = 2
    puts "in body"
    p instance_methods(false).sort
  end
end
class K
  def late = 6
end
p K.instance_methods(false).sort
# a list on a constant elsewhere is not changed by one on self in a body
class L; def l1 = 1; end
p L.instance_methods(false)
class L; def l2 = 2; end
p L.instance_methods(false).sort
