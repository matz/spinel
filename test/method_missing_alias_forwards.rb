# An alias of a method_missing that forwards the name it is handed is handed a
# name no call of the program is missing. (NoMethodError)
class Shelf
  def hidden = :hidden
  def lent(n) = [:lent, n]
end

class Desk
  if ARGV.empty?
    def method_missing(name, *args) = Shelf.new.__send__(name, *args)
  end
  alias relay method_missing
end

p Desk.new.relay(:hidden), Desk.new.lent(1)

class Table
  if ARGV.empty?
    def method_missing(name, *args) = Shelf.new.__send__(name, *args)
  else
    def method_missing(name, *args) = nil
  end
  alias_method :relay, :method_missing
end

p Table.new.relay(:hidden)

# A method the program names like a copy is none.
class Drawer
  define_method(:"method_missing#own") { |name, *args| Shelf.new.__send__(name, *args) }
end

p Drawer.new.send(:"method_missing#own", :hidden)

class Lamp
  def method_missing(name, *args) = Shelf.new.__send__(name, *args)
  alias relay method_missing
end

p Lamp.new.relay(:hidden), Lamp.new.lent(2)
