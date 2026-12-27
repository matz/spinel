# spinel: not-cruby -- the macro's define_method of a computed name raises NotImplementedError where it runs
# A class-body macro called on a receiver of no known class with a count it
# cannot take, in one method, and, in another method, by a splat whose count
# is known only at run time: the first raises ArgumentError, and the second,
# which runs the macro's body, NotImplementedError.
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
begin
  again(k, [:done, :boolean])
rescue NotImplementedError => e
  puts e.message
end
