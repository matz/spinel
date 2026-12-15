# A send of a computed name on a receiver with no type reaches every method
# of the program, a mixin's hook and a helper nothing calls among them. A
# mixin into the parameter of such a method does not refuse the program:
# the send never names it here, and the hooks run at their mixins.
module M
  def m = :m
end

# The hook of an include, and a helper no call names
module H
  def self.included(base)
    base.extend M
  end
  def self.helper(base)
    base.extend M
  end
end

# ActiveSupport::Callbacks' shape: an extended hook whose class_eval includes
module Inner
  def self.included(base)
    base.extend M
  end
  def inner = :inner
end
module Outer
  def self.extended(base)
    base.class_eval do
      include Inner
    end
  end
end

class C
  include H
  def hi(x) = :hi
end
class D
  extend Outer
  def hi(x) = :d_hi
end

class Call
  def initialize(m) = @m = m
  def make
    lambda do |target, value|
      target.send(@m, target)
    end
  end
end

l = Call.new([:h, :i].join.to_sym).make
p l.call(C.new, 1), l.call(D.new, 1)
p C.m, D.m, D.new.inner, D.ancestors.take(2)
