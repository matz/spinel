# A Kernel function called in a class method, where a subclass defines a class
# method of that name: the class itself runs Kernel's function, the subclass
# its own method, as CRuby's lookup of self's singleton class has it.
class KfcBase
  def self.go = rand(1)
  def self.conv = Integer("3")
  def self.fmt = format("%d", 1)
  def self.spf = sprintf("%d", 5)
  def self.arr = Array(nil)
  def self.dyn(name) = send(name, 1)
  def self.lit = send(:rand, 1)
end
class KfcSub < KfcBase
  def self.rand(n) = :sub
  def self.Integer(n) = :sub
  def self.format(*) = :sub
  def self.sprintf(*) = :sub
  def self.Array(x) = :sub
end
class KfcDeep < KfcSub; end
class KfcOther < KfcBase; end
class KfcOver < KfcDeep
  def self.rand(n) = :over
end
[KfcBase, KfcSub, KfcDeep, KfcOther, KfcOver].each do |k|
  p [k, k.go, k.conv, k.fmt, k.spf, k.arr, k.dyn(:rand), k.lit]
end

class KfcSelfBase
  class << self
    def go = format("%d", 2)
  end
end
class KfcSelfSub < KfcSelfBase
  class << self
    def format(*) = "sub"
  end
end
p KfcSelfBase.go
p KfcSelfSub.go

# a computed send in a class method reaches a subclass's override
class KfcSend
  def self.foo(n) = 1
  def self.call_it(name) = send(name, 1)
end
class KfcSendSub < KfcSend
  def self.foo(n) = :sub
end
p KfcSend.call_it(:foo)
p KfcSendSub.call_it(:foo)
