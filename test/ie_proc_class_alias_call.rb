# A receiverless call in a Proc that instance_exec / instance_eval binds
# to a class reaches a class-side alias of the class.
class C
  def self.orig = 7
  class << self
    alias saved orig
    alias_method :kept, :orig
  end
end
class D
  def self.base = 3
  singleton_class.alias_method :more, :base
end
pr = proc { saved }
p C.instance_exec(&pr)
p C.instance_eval(&pr)
q = proc { kept + 1 }
p C.instance_exec(&q)
r = proc { more * 2 }
p D.instance_eval(&r)
