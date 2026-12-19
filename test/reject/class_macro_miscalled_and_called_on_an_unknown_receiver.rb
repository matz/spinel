# A class-body macro reached by a call with a count it cannot take and, in
# another method, by a splat whose count is known only at run time: the
# splat may run the macro's body with any name, so its define_method is
# refused even though the first call alone would only raise ArgumentError.
module Macros
  def attribute(name, type)
    define_method(name) { type }
  end
end

class Todo
  extend Macros
  attribute :title, :string
end

class Box
  def todo = Todo
  def other = 1
end

def first(k) = (k.attribute rescue $!.class)
def again(k, args) = k.attribute(*args)

k = Box.new.send(ARGV.empty? ? :todo : :other)
p first(k)
again(k, [:done, :boolean])
p Todo.new.done
