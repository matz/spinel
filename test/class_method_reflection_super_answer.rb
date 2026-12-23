# A class method named like a Class or Module reflection whose body uses its
# super's answer runs the builtin list on the class the call is on: with no
# argument, true, false, nil or a value the run gives, on a subclass, on a
# module, and for the public, private and protected forms.
module Greet
  def hi; end
end
class K
  include Greet
  def x; end
  def y; end
  protected def pr; end
  private def pv; end
  def self.instance_methods(all = true) = super - [:y]
  def self.public_instance_methods(*a) = super(false).sort
  def self.private_instance_methods(all = true) = super.grep(/\Ap/)
  def self.protected_instance_methods(all = true) = super(all) + [:extra]
  def self.included_modules = super.first(1)
end
class Sub < K
  def z; end
  def y; end
end
class Plain
  def a; end
  def self.instance_methods(all = true) = super.size >= 1 ? super : []
end
class Fixed
  def f; end
  def self.instance_methods(*a) = super(false)
  class << self
    def public_instance_methods(all = true) = super.reverse
  end
end
module Mixed
  include Greet
  def m; end
  def self.instance_methods(all = true) = super + [:mm]
  def self.included_modules = super.size
end

p K.instance_methods(false).sort
p K.instance_methods(true).include?(:hi), K.instance_methods.include?(:y)
p K.instance_methods(nil).sort
flag = [true, false].last
p K.instance_methods(flag).sort
p Sub.instance_methods(false).sort
p Sub.instance_methods.include?(:x), Sub.instance_methods.include?(:y)
p K.public_instance_methods, Sub.public_instance_methods(true)
p K.private_instance_methods(false), Sub.private_instance_methods(false)
p K.private_instance_methods.include?(:puts)
p K.protected_instance_methods(false), K.protected_instance_methods.include?(:pr)
p Sub.protected_instance_methods(false)
p K.included_modules, Sub.included_modules
p Plain.instance_methods(false)
p Fixed.instance_methods, Fixed.public_instance_methods(false)
p Mixed.instance_methods(false), Mixed.instance_methods.sort, Mixed.included_modules
