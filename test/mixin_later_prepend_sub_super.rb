module Loud; def speak = "LOUD " + super; end
class Dog; def speak = "woof"; end
class Puppy < Dog; def speak = "pup " + super; end
d = Puppy.new
puts d.speak
class Dog; prepend Loud; end
puts d.speak
