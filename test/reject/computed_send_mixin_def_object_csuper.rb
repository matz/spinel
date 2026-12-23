# spinel: reject-subclass: Object#extend is not supported by AOT compilation
# A method of Object that a `super` in a class method reaches is still refused: each chain ends in Object, which has no written superclass link.
module M
  def m = :m
end
class Object
  def helper(base)
    base.extend M
  end
end
class H
  def self.helper(base) = super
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
H.helper(C.new)
