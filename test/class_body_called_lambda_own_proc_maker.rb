# A program's own proc method: an alias of lambda to it is no Kernel
# maker, and a call of it after a moved .call may set the last word.
class D
  def self.proc(&b) = -> { }
  class << self; alias lambda proc; end
  lambda { private }[]
  def f = 1
end
p D.public_method_defined?(:f)
class K
  def self.proc(&b) = b.call
  x = [-> { private }[], -> { private }.call, proc { public }]
  def f = 1
end
p K.public_method_defined?(:f)
