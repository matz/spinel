# spinel: not-cruby -- the macro's define_method of a computed name raises NotImplementedError where it runs
# A class-body macro that defines a method named by its parameter, called
# again with a count it takes on a receiver of no known class. The call may
# reach the macro or a method of another class, so the program compiles, with
# a warning, and the macro's own body raises when the call does reach it.
module Macros
  def attribute(name, type)
    define_method(name) { type }
  end
end

class Rule
  attr_reader :attribute

  def initialize(attribute)
    @attribute = attribute
  end
end

class Todo
  extend Macros
  attribute :title, :string
end

class Box
  def rule = Rule.new(:title)
  def todo = Todo
end

k = Box.new.send(ARGV.empty? ? :todo : :rule)
p((k.attribute rescue $!.class))
begin
  k.attribute(:done, :boolean)
rescue NotImplementedError => e
  puts e.message
end
