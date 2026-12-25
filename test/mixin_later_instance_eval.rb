module Loud; def speak = "LOUD " + super; end
class Dog; def speak = "woof"; end
d = Dog.new
puts d.instance_eval { speak }
class Dog; prepend Loud; end
puts d.instance_eval { speak }
