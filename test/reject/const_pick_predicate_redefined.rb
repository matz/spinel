# The predicate is defined twice, so which class Impl holds is left to the run. (CRuby prints B.)
module M
  def self.on? = RUBY_ENGINE == "jruby"
  def self.on? = !(RUBY_ENGINE == "jruby")
end
class A; end
class B; end
Impl = case
       when M.on? then B
       else A
       end
class C < Impl; end
p C.superclass
