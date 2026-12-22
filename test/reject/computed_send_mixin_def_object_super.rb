# spinel: reject-subclass: Object#extend is not supported by AOT compilation
# A method of Object that a `super` in an instance method reaches is still refused: each chain ends in Object, which has no written superclass link.
module M
  def m = :m
end
class Object
  def helper(base)
    base.extend M
  end
end
class H
  def helper(base) = super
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
H.new.helper(C.new)
