# A class-body macro that defines a method named by its parameter, beside a
# reader of the same name called with no argument on a receiver of no known
# class. The reader's call lists the class's macro among its targets, but it
# passes a count the macro cannot take, so it raises ArgumentError before
# the macro's body runs: the macro's define_method is expanded per class
# body and is not refused for that call.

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
  attribute :done, :boolean

  # a class method of the name, not brought in by extend
  def self.label(name, text)
    define_method(name) { text }
  end
  label :caption, "todo"
end

class Item
  def label = "item"
end

class Box
  def rule = Rule.new(:title)
  def todo = Todo
  def item = Item.new
end

# the receivers hold values of no known class (a computed send's answer)
pick = ARGV.empty? ? :rule : :todo
rules = [Box.new.send(:rule), Box.new.send(pick)]
p rules.map { |rule| rule.attribute }

# where the receiver is the class at run time, the call raises as in CRuby
klass = Box.new.send(ARGV.empty? ? :todo : :rule)
begin
  klass.attribute
rescue ArgumentError => e
  p [e.class, e.message]
end
begin
  klass.attribute(:only)
rescue ArgumentError => e
  p [e.class, e.message]
end

other = Box.new.send(ARGV.empty? ? :todo : :item)
begin
  other.label
rescue ArgumentError => e
  p [e.class, e.message]
end
p Box.new.send(ARGV.empty? ? :item : :todo).label

t = Todo.new
p [t.title, t.done, t.caption]
