# A send of a name the run picks, on a receiver that may be the class: the
# arm for the macro's name runs the macro, whose define_method of a
# parameter's name cannot be compiled.
module Macros
  def attribute(name, type)
    define_method(name) { type }
  end
end

class Todo
  extend Macros
  attribute :title, :string
end

class Runner
  def run(r, t, *a) = r.public_send(t, *a)
end

p Runner.new.run(3, ARGV.empty? ? :to_s : :attribute)
Runner.new.run(Todo, ARGV.empty? ? :attribute : :to_s, :body, :text)
p Todo.new.body
