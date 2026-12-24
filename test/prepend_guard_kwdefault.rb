class Dog
  def speak(x, k: 1) = "woof#{x}#{k}"
end
module Loud
  def speak(x, k: 7)
    x += 1
    super
  end
end
d = Dog.new
puts d.speak(1)
class Dog
  prepend Loud
end
puts d.speak(1)
puts d.speak(1, k: 2)
