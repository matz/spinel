# --emit-rbs declares a class the compiler keys apart from its Ruby name: a
# leaf two modules share (A::Item, B::Item), one a builtin has (A::String),
# and a name the program spells with a double underscore (Http__Client).
module A
  class Item
    def v = 1
  end
  class String
    def s = "a"
  end
end
module B
  class Item
    def v = "b"
  end
end
class Shelf
  def first = A::Item.new
end
class Http__Client
  def get = "ok"
end
p Shelf.new.first.v, B::Item.new.v, A::String.new.s, Http__Client.new.get
