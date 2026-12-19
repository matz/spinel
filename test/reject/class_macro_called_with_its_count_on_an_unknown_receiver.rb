# A class-body macro that defines a method named by its parameter, called
# again with a count it takes on a receiver of no known class: the call may
# run the macro's body with any name, so its define_method is refused, as
# where no reader of the name stands beside it.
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
k.attribute(:done, :boolean)
p Todo.new.done
