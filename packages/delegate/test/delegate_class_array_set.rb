# A DelegateClass(Array) in a program that loads set.rb, which enumerates
# map!, select! and keep_if by name, and has a method `index` that takes
# keywords only: the delegating methods take what the Array's take.
require "delegate"
class Shelf
  def index(name:) = name
end
class Books < DelegateClass(Array)
end
b = Books.new(["Dune", "Emma", "Dune"])
p b.to_set.size
p b.index("Emma"), b.index { |x| x == "Emma" }, b.first, b.first(2), b.size
p Shelf.new.index(name: 1)
p b.map!(&:upcase), b.select! { |x| x > "E" }
p b.enum_for(:keep_if).each { |x| x > "F" }, b.__getobj__
