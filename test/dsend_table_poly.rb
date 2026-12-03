# A send by a name the run gives, over receivers of several classes, with
# inheritance, an included module and a prepended override.
module Greet
  def greet(who) = "#{tag} greets #{who}"
  def wave = "#{tag} waves"
end

module Loud
  def speak = super.upcase + "!"
end

class Animal
  include Greet
  def initialize(n) = @n = n
  def tag = "animal(#{@n})"
  def speak = "..."
  def legs = 4
end

class Dog < Animal
  def tag = "dog(#{@n})"
  def speak = "woof"
end

class Bird < Animal
  prepend Loud
  def speak = "tweet"
  def legs = 2
end

class Fish
  def tag = "fish"
  def speak = "blub"
  def legs = 0
  def wave = "fish fins"
end

zoo = [Animal.new("a"), Dog.new("d"), Bird.new("b"), Fish.new]
%w[speak legs tag wave].each do |base|
  zoo.each do |z|
    m = "#{base}"
    puts "#{z.class}: #{m} -> #{z.send(m)}"
  end
end
zoo.each do |z|
  sel = ["gr", "eet"].join
  begin
    puts z.send(sel.to_sym, "you")
  rescue NoMethodError => e
    puts "NoMethodError: #{e.message}"
  end
end
zoo.each_with_index do |z, i|
  nm = i.even? ? "sp" + "eak" : "le" + "gs"
  puts z.public_send(nm).inspect
end
