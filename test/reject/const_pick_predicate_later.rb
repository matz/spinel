# the predicate is not defined yet where the constant is assigned (CRuby
# raises NameError)
class A; end
class B; end
Impl = if M.on?
  A
else
  B
end
module M
  def self.on? = false
end
class K < Impl; end
p K.superclass
