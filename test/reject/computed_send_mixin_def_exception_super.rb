# spinel: reject-subclass: Object#extend is not supported by AOT compilation
# A method of Exception that a `super` in a subclass of StandardError reaches is still refused.
module M
  def m = :m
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
class Exception
  def helper(base) = (base.extend M; :done)
end
class H < StandardError
  def helper(base) = super
end
p H.new.helper(C.new)
