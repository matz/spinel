# A `prepend M` in a `class << self` inside a class method puts M in front of
# the class's own class methods once the method runs, not before.
module Loud
  def speak(word, mark: "!") = "Loud(" + super + ")"
  def only = :only
end

class Dog
  def self.speak(word, mark: "!") = "Dog #{word}#{mark}"
  def self.twice = speak("a") + speak("b", mark: "?")
  def self.loud!
    class << self
      prepend Loud
    end
    self
  end
end

p Dog.speak("x"), Dog.twice, Dog.respond_to?(:only)
Dog.loud!
p Dog.speak("x"), Dog.twice, Dog.only

# a module's own singleton class
module Mapping
  @name = "map"
  def self.speak(word, mark: "!") = "#{@name} #{word}#{mark}"
  def self.finalize!
    class << self
      prepend Loud
    end
    freeze
  end
end

p Mapping.speak("y")
Mapping.finalize!
p Mapping.speak("y"), Mapping.only, Mapping.frozen?

# an include there is behind them
class Cat
  def self.speak(word) = "Cat #{word}"
  def self.loud!
    class << self
      include Loud
    end
  end
end

p Cat.respond_to?(:only)
Cat.loud!
p Cat.speak("z"), Cat.only

# a frozen class or module refuses it, and nothing is mixed in
class Cow
  def self.speak(word) = "Cow #{word}"
  def self.loud!
    class << self
      prepend Loud
    end
  end
end
class Hen
  def self.loud! = extend(Loud)
end
Cow.freeze
Hen.freeze
begin
  Cow.loud!
rescue FrozenError => e
  puts e.message
end
begin
  Hen.loud!
rescue FrozenError => e
  puts e.message
end
p Cow.speak("m"), Cow.respond_to?(:only), Hen.respond_to?(:only)

# a module the class body extended before goes in front too
class Pig
  extend Loud
  def self.speak(word, mark: "!") = "Pig #{word}#{mark}"
  def self.loud!
    class << self
      prepend Loud
    end
  end
end

p Pig.speak("o"), Pig.only
Pig.loud!
p Pig.speak("o")

# so does a class whose singleton class alone is frozen
class Owl
  def self.speak(word) = "Owl #{word}"
  def self.loud!
    class << self
      prepend Loud
    end
  end
end
Owl.singleton_class.freeze
begin
  Owl.loud!
rescue FrozenError => e
  puts e.message
end
p Owl.speak("h"), Owl.frozen?
