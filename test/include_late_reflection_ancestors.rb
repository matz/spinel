module Loud
  def speak(x = "!"); "LOUD " + super(x); end
  def shout(a, b: 2); "shout #{a} #{b}"; end
end
class Animal
  def speak(x = "."); "animal#{x}"; end
end
class Dog < Animal; end
d = Dog.new
puts d.speak
puts d.speak("?")
puts (d.shout(1) rescue "nomethod")
puts d.respond_to?(:shout)
puts Dog.ancestors.first(3).inspect
puts Dog.instance_method(:speak).owner
class Dog
  include Loud
end
puts d.speak
puts d.speak("?")
puts d.shout(1, b: 5)
puts d.respond_to?(:shout)
puts Dog.ancestors.first(3).inspect
puts Dog.instance_method(:speak).owner
