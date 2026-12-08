# A send of a run-time name on a receiver that holds only instances reaches
# no class method of the name: Callback's controller is a Ctl, so the
# macro's define_method(name) is not reachable at run time, though a
# Symbol literal of the macro's name (:attribute) is a possible name.
module Macros
  def attribute(name, type)
    define_method(name) { type }
  end
end

class Rule
  attr_reader :attribute

  def initialize(a)
    @attribute = a
  end
end

class Todo
  extend Macros
  attribute :title, :string
end

class Callback
  def initialize(n)
    @name = n
  end

  def run(controller)
    controller.send(@name)
  end
end

class Ctl
  def hello = :hi
end

p Todo.new.title
p Rule.new(:x).attribute
p Callback.new(ARGV.size > 3 ? :attribute : :hello).run(Ctl.new)
p Todo.name
