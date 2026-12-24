# An include in a method body of a module that a local holds is refused in
# a class of the program also for a module of the runtime: the class does
# not get Comparable. It compiled before, and `<` raised NoMethodError where
# CRuby prints true.
class Box
  attr_reader :size
  def initialize(size) = @size = size
  def <=>(other) = size <=> other.size
  def self.mix(mod) = include(mod)
end
Box.mix(Comparable)
p Box.new(1) < Box.new(2)
