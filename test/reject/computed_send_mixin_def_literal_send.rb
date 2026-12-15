# spinel: reject-subclass: Object#extend is not supported by AOT compilation
# A mixin into the parameter of a method a send of a computed name may reach is still refused when a send of a literal name calls the method.
module M
  def m = :m
end
module H
  def self.helper(base)
    base.extend M
  end
end
class C
  def hi(x) = :hi
end
class Call
  def initialize(m) = @m = m
  def make
    lambda do |target, value|
      target.send(@m, target)
    end
  end
end
p Call.new([:h, :i].join.to_sym).make.call(C.new, 1)
H.__send__(:helper, C)
