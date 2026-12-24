class Animal; def speak = "animal"; end
module Kind; def speak = "kind"; end
class Dog < Animal; def speak = "dog " + super; end
d = Dog.new
puts d.speak
class Dog; include Kind; end
puts d.speak
