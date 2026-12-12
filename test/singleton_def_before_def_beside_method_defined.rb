# A method_defined? or private_method_defined? of a module's instance side
# reports no class method, so the class method a later `def self.` adds is
# still absent from a call made before it: the builtin's runs, or the call
# raises NoMethodError.
def t = yield
module M; end
p((t { Kernel.format("%d", 1) } rescue $!.class))
p((t { Math.sqrt(16) } rescue $!.class))
p((t { Kernel.fmt2(1) } rescue $!.class))
p((t { M.mm(1) } rescue $!.class))
p [Kernel.private_method_defined?(:format), Math.private_method_defined?(:sqrt)]
p [Kernel.method_defined?(:fmt2), M.method_defined?(:mm)]
module Kernel
  def self.format(*a) = [:ks, a]
  def self.fmt2(*a) = [:ks, a]
end
module Math
  def self.sqrt(*a) = [:ms, a]
end
module M
  def self.mm(*a) = [:mm, a]
end
p((t { Kernel.format("%d", 2) } rescue $!.class))
p((t { Math.sqrt(25) } rescue $!.class))
p((t { Kernel.fmt2(2) } rescue $!.class))
p((t { M.mm(2) } rescue $!.class))
p [Kernel.private_method_defined?(:format), Math.private_method_defined?(:sqrt)]
p [Kernel.method_defined?(:fmt2), M.method_defined?(:mm)]
