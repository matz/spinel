# spinel: reject-unsupported: a prepended module's method of the name calls super
module Wrapper
  def value = super()
end

class Base
  def value(x) = 7
end

class Example < Base
  def self.change
    define_method(:value) { |x = super(0)| x }
  end

  def value(x = 0) = 11
  prepend Wrapper
end

obj = Example.new
p obj.value
Example.change
p obj.value
