class Dog
  def speak(x = 1) = "woof#{x}"
end
module Loud
  def speak(x = 5) = super.upcase
end
d = Dog.new
puts d.speak
puts d.speak(2)
class Dog
  prepend Loud
end
puts d.speak
puts d.speak(2)
