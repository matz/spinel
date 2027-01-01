# spinel: reject-unsupported: a prepended module's method of the name calls super
module Wrapper
  def value(x) = x == 0 ? 99 : super(0)
end

class Example
  def value(x) = 11
  def self.change
    define_method(:value) { |x| 22 }
  end
  prepend Wrapper
end

obj = Example.new
p obj.value(1)
Example.change
p obj.value(1)

module Wrapper
  def value(x) = super(x)
end

p obj.value(1)
