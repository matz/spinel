# A class method named like a Class reflection whose body is only a super
# handing on its parameters answers as the builtin, on the class and on a
# subclass.
class K
  def x; end
  def self.instance_methods(all = true) = super
  def self.private_instance_methods(all = true) = super
end
class Sub < K
  def y; end
end
p K.instance_methods(false), Sub.instance_methods(false)
p K.private_instance_methods(false)
