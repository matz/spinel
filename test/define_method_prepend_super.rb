module Wrapper
  def label = [:wrapped, super]
  def value(x) = super(x + 1)
end
class Example
  def label = :original
  def value(x) = x
  def self.change
    define_method(:label) { :changed }
    define_method(:value) { |x| x * 2 }
  end
  prepend Wrapper
end

obj = Example.new
p obj.label, obj.value(3)
Example.change
p obj.label, obj.value(3)
