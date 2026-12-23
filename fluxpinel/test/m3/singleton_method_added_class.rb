# singleton_method_added for each way a class or a module gets a method.
module Nm; module CM
 private def singleton_method_added(name); super; puts "sma #{self} #{name}"; end
end; end
class Bs; extend Nm::CM; def self.scope(n, &b) = singleton_class.define_method(n, &b); end
class Rp < Bs
  def self.open = 1
  scope(:close) { 2 }
  class << self; def k = 1; alias z k; attr_reader :ar; end
  class << self; private def pk = 1; end
  define_singleton_method(:dsm) { 1 }
  singleton_class.alias_method :aa, :open
end
Rp.instance_eval { def ie = 1 }
def Rp.out = 1
module Mm; def self.singleton_method_added(n) = puts("Mm #{n}"); def self.a = 1; module_function; def b = 1; end
class Nohook; def self.x = 1; end
p Rp.open, Rp.z
