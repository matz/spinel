# A method body prepend of a module another method extends the class with:
# the extend alone puts it behind the class methods
module Loud
  def hi = :loud
end
class Dog
  def self.hi = :dog
  def self.loud!
    class << self
      prepend Loud
    end
  end
  def self.quiet! = extend(Loud)
end
Dog.quiet!
p Dog.hi
Dog.loud!
p Dog.hi
