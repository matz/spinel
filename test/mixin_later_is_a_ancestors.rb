module Loud; def speak = "LOUD"; end
class Dog; def speak = "woof"; end
d = Dog.new
p d.is_a?(Loud)
p Dog.ancestors.include?(Loud)
class Dog; include Loud; end
p d.is_a?(Loud)
