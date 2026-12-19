# A send of a name a parameter holds is refused by its own message also where
# every call of the method passes a count of arguments it cannot take.
module Macros
  def attribute(name, type)
    send(type, name)
  end
end

class Todo
  extend Macros
end

class Box
  def mk = Todo
  def other = 1
end

k = Box.new.send(ARGV.empty? ? :mk : :other)
p((k.attribute rescue $!.class))
