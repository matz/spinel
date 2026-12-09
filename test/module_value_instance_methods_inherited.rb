# The inherited forms of the instance method lists on a module held in a
# value, and the protected and private forms on a class or a module.
module Greet
  def hello = 1
  private def secret = 2
  protected def guarded = 3
end

class Base
  def base_pub = 1
  protected def base_prot = 2
  private def base_priv = 3
end

class Kid < Base
  include Greet
  def kid_pub = 1
  protected def kid_prot = 2
  private def kid_priv = 3
end

[1].each do
  m = Module.new do
    include Greet
    def own = 1
    private def own_priv = 2
  end
  p m.instance_methods.sort
  p m.public_instance_methods
  p m.protected_instance_methods
  p m.private_instance_methods.sort
  p m.private_instance_methods(false)
end

p Kid.protected_instance_methods
p Kid.protected_instance_methods(true)
p Kid.protected_instance_methods(false)
p Base.protected_instance_methods
p Greet.protected_instance_methods
p Greet.private_instance_methods
p Kid.private_instance_methods.first(3)
p Kid.private_instance_methods.include?(:puts)
p Kid.private_instance_methods.include?(:kid_pub)
p Kid.private_instance_methods(true).size == Kid.private_instance_methods.size

def lists(mod)
  [mod.protected_instance_methods, mod.private_instance_methods.first(1)]
end
p lists(Kid)
p lists(Base)
k = Kid
p k.protected_instance_methods, k.private_instance_methods.first(3)
