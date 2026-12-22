# spinel: reject-subclass: Object#extend is not supported by AOT compilation
# A method of Data that a `super` in a Data.define class reaches is still refused.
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
Call.new([:h, :i].join.to_sym).make.call(C.new, 1)
class Data
  def self.helper(base) = (base.extend M; :done)
end
class H < Data.define(:a)
  def self.helper(base) = super
end
p((H.helper(C.new) rescue :rescued))
