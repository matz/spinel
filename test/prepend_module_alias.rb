# An alias a prepended module makes is a method of the module, so it answers
# in front of the class's own method of the name, as the module's defs do.
module Loud
  def speak(word, mark: "!") = "Loud #{word}#{mark}"
  alias say speak
  alias_method :tell, :say
end

class Dog
  def speak(word) = "Dog #{word}"
  def say(word) = "Dog says #{word}"
  prepend Loud
end

class Puppy < Dog; end

# a class with no method of either name
class Cat
  prepend Loud
end

p Dog.new.speak("a"), Dog.new.say("b"), Dog.new.tell("c", mark: "?")
p Puppy.new.say("d")
p Cat.new.say("e"), Cat.new.tell("f")
p Cat.new.respond_to?(:tell), Cat.new.send(:say, "g")

# the alias answers once the prepend has run
module Late
  def name = "Late"
  alias title name
end

class Book
  def title = "Book"
end

p Book.new.title
class Book
  prepend Late
end
p Book.new.title

module Shout
  def loud = upcase + "!"
  alias shout loud
end

class String
  prepend Shout
end
p "a".shout
