# A method the program names like the compiler's copies of a method_missing is
# none: any name may be handed to it. (NoMethodError)
class Shelf
  def hidden = :hidden
  def lent(n) = [:lent, n]
end

class Drawer
  define_method(:"method_missing#own") { |name, *args| Shelf.new.__send__(name, *args) }
end

p Drawer.new.send(:"method_missing#own", :hidden)
p Drawer.new.send(:"method_missing#own", :lent, 1)
