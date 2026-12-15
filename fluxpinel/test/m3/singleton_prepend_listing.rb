# The lists of method names of a receiver with a module that its singleton
# class prepends.

module VisP
  private
  def vf = :p
  def only = 1
  protected
  def vg = :pg
  public
  def pub = 2
end
class VisC
  def self.vf = :c
  def self.vg = :cg
  def self.own = 1
  singleton_class.prepend VisP
end

# singleton_methods reads the methods of the singleton class itself first.
p VisC.singleton_methods.sort
p VisC.singleton_methods(false).sort
p VisC.methods(false).sort

# The lists without the ancestors read the prepended modules too.
p [VisC.public_methods(false).include?(:vf), VisC.private_methods(false).include?(:vf)]
p [VisC.public_methods(false).include?(:vg), VisC.protected_methods(false).include?(:vg)]
p [VisC.public_methods(false).include?(:pub), VisC.private_methods(false).include?(:only)]
p [VisC.public_methods(false).include?(:own), VisC.private_methods(false).include?(:own)]

# A subclass does not list the methods of the superclass without the ancestors.
class VisD < VisC; end
p VisD.singleton_methods.sort
p VisD.singleton_methods(false)
p [VisD.public_methods(false).include?(:pub), VisD.private_methods(false).include?(:only)]

# The same for an object.
o = Object.new
def o.vf = :o
def o.own = 1
o.singleton_class.prepend VisP
p o.singleton_methods.sort
p o.singleton_methods(false).sort
p o.methods(false).sort
p [o.public_methods(false).include?(:vf), o.private_methods(false).include?(:vf)]
p [o.public_methods(false).include?(:pub), o.private_methods(false).include?(:only)]
p [o.public_methods(false).include?(:own), o.protected_methods(false).include?(:vg)]

# The lists without the ancestors of a class have the singleton methods
# of the superclasses and of the modules they extend, then the methods of
# Class alone.
module E
  def em = 1
  private def ep = 1
end
class X
  def self.xs = 1
  extend E
  class << self
    private def xp = 1
  end
end
class Y < X; def self.ys = 1; end
class Z < Y; singleton_class.prepend VisP; end
[X, Y, Z].each do |k|
  pub = k.public_methods(false)
  pri = k.private_methods(false)
  p %i[xs ys em pub new instance_methods puts object_id].map { |n| pub.include?(n) }
  p %i[xp ep only inherited puts initialize].map { |n| pri.include?(n) }
  p k.methods(false).sort, k.singleton_methods(false).sort, k.singleton_methods.sort
end

# Those of an object have the methods of the modules that it extends.
x = X.new
def x.os = 1
x.extend(E)
p %i[os em xs object_id].map { |n| x.public_methods(false).include?(n) }
p %i[ep puts initialize].map { |n| x.private_methods(false).include?(n) }

# Those of an object have no method of a module that its class prepends.
module PreM
  def foo = 1
  def only_m = 1
  private def bar = 1
end
class PreC
  prepend PreM
  def bar = 2
  private def foo = 2
end
pc = PreC.new
p %i[foo only_m bar].map { |n| pc.public_methods(false).include?(n) }
p %i[foo only_m bar].map { |n| pc.private_methods(false).include?(n) }
pc.singleton_class.prepend(Module.new { private def bar = 3 })
p %i[foo only_m bar].map { |n| pc.public_methods(false).include?(n) }
p %i[foo only_m bar].map { |n| pc.private_methods(false).include?(n) }

# No prepend: the lists are those of the singleton class.
class Plain
  def self.a = 1
  class << self
    private
    def b = 2
  end
end
p Plain.singleton_methods, Plain.methods(false)
p [Plain.public_methods(false).include?(:a), Plain.private_methods(false).include?(:b)]
