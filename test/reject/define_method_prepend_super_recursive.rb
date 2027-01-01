# spinel: reject-unsupported: a prepended module's method of the name calls super
module Wrapper
  def value(x) = super(x)
end

class Base
  def value(x) = 7
end

class Example < Base
  def value(x) = x == 0 ? 11 : super(0)
  def self.change
    define_method(:value) { |x| 22 }
  end
  prepend Wrapper
end

obj = Example.new
p obj.value(1)
Example.change
p obj.value(1)
