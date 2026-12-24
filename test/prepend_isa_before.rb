class Dog
  def speak = "woof"
end
module Loud
  def speak = "loud"          # no super
  def other = "o"
end
puts Dog.new.speak
puts Dog.new.is_a?(Loud)
puts Loud === Dog.new
class Dog
  prepend Loud
end
puts Dog.new.speak
puts Dog.new.is_a?(Loud)
puts Loud === Dog.new
puts Dog.include?(Loud)
