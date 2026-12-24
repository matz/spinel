module Loud
  def extra; "extra"; end
end
class Dog
  def speak; "woof"; end
end
d = Dog.new
puts d.respond_to?(:extra)
puts d.is_a?(Loud)
class Dog
  include Loud
end
puts d.respond_to?(:extra)
