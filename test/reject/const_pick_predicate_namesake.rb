# the predicate of X::M is not that of the top-level M (CRuby prints A)
module X
  module M
    def self.on? = false
  end
end
module M
  extend(Module.new { define_method(:on?) { true } })
end
class A; end
class B; end
Impl = if M.on?
  A
else
  B
end
class K < Impl; end
p K.superclass
