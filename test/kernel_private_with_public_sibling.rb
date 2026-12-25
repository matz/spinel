module Kernel
  def kdef = :k
  private def kpriv = :p
end
p kdef
p (self.kpriv rescue "NoMethodError")
p (1.kpriv rescue "NoMethodError")
