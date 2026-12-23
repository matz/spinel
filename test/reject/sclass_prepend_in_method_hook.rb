# A method body prepend of a module whose prepend_features may mix nothing in
module Loud
  def self.prepend_features(base) = puts("no")
  def hi = :loud
end
class Dog
  def self.hi = :dog
  def self.loud!
    class << self
      prepend Loud
    end
  end
end
Dog.loud!
p Dog.hi
