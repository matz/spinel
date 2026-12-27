# two aliases of one name in `class << K` bodies outside K, each of the def in effect
class Row
  def self.at(n) = "old #{n}"
end
class << Row
  alias saved at
  def at(n) = "new #{n}"
end
p [Row.saved(1), Row.at(1)]
p Row.method(:saved).call(2), Row.send(:saved, 3), Row.public_send("saved", 4)
class << Row
  alias saved at
  def at(n) = "newer #{n}"
end
p [Row.saved(1), Row.at(1)]
p Row.method(:saved).call(2), Row.send(:saved, 3), Row.public_send("saved", 4)

# alias_method, an operator, and a subclass that inherits both names
class Table
  def self.[](n) = "old #{n}"
end
class Wide < Table
end
class << Table
  alias_method :fetch, :[]
  def [](n) = "new #{n}"
end
p [Table.fetch(1), Table[1], Wide.fetch(1), Wide[1]]
class << Table
  alias_method :fetch, :[]
  def [](n) = "newer #{n}"
end
p [Table.fetch(1), Table[1], Wide.fetch(1), Wide[1]]

# in a module, and of a def with super
module Tool
  def self.run(n) = "old #{n}"
end
class << Tool
  alias kept run
  def run(n) = "new #{n}"
end
p [Tool.kept(1), Tool.run(1)]
class << Tool
  alias kept run
  def run(n) = "newer #{n}"
end
p [Tool.kept(1), Tool.run(1)]
class Base
  def self.name_of(n) = "base #{n}"
end
class Leaf < Base
  def self.name_of(n) = "leaf " + super
end
class << Leaf
  alias kept name_of
  def name_of(n) = "leaf2 " + super
end
p [Leaf.kept(1), Leaf.name_of(1)]
class << Leaf
  alias kept name_of
  def name_of(n) = "leaf3 " + super
end
p [Leaf.kept(1), Leaf.name_of(1)]

# what the last alias leaves on a Method, under a visibility word, and after an undef
class Rec
  def self.at(n) = "old #{n}"
end
class << Rec
  alias saved at
  alias saved2 saved
  def at(n) = "new #{n}"
end
p Rec.method(:saved).name, Rec.method(:saved).original_name, Rec.method(:saved).owner == Rec.singleton_class, Rec.method(:saved).arity
p Rec.method(:saved) == Rec.method(:saved2), Rec.saved2(5)
class << Rec
  alias saved at
  private :saved
  def at(n) = "newer #{n}"
end
p Rec.saved2(5), Rec.respond_to?(:saved), Rec.send(:saved, 1)
begin; Rec.saved(1); rescue NoMethodError => e; puts e.message; end
class << Rec
  alias saved at
  undef at
end
p Rec.saved(3), Rec.respond_to?(:at)
p Rec.singleton_methods(false).sort
x = [Rec, String].first
p x.saved(4)
