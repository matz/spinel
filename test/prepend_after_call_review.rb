module Loud; def speak; "LOUD " + super; end; end
class Dog; def speak; "woof"; end; end
d = Dog.new
puts d.speak
class Dog; prepend Loud; end
puts d.speak
