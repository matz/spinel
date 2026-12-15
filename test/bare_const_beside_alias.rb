# One class reopened through a constant alias says nothing about the bare
# constants of the rest of the program: a name the lookup cannot reach still
# raises NameError, and does not bind to a class that only shares its leaf.
module Printing
  class Label
    def initialize(n) = @n = n
    def name = @n
  end
  class Page
    def self.kind = "printed"
  end
end

module Shop
  class Item
    def hello = "hello"
  end
end
Goods = Shop::Item
class Goods
  def hi = "hi"
end

module Mail
  module Sender
    def self.label(n)
      return n if Label.find(name: n).nil?
      "new"
    end

    def self.page = Page.kind
  end
end

puts Printing::Label.new("a").name
puts Printing::Page.kind
puts Shop::Item.new.hi
begin
  Mail::Sender.label("q")
rescue NameError => e
  puts e.class, e.message
end
begin
  Mail::Sender.page
rescue NameError => e
  puts e.class, e.message
end
p defined?(Label)

# What is written through an alias is in the class it names, and a read
# there finds it.
module Limits
  DEPTH = 7
end
module Widths
  WIDE = 8
end
module Geo
  class Shape
    def sides = SIDES
    def edges = EDGES
    def depth = DEPTH
    def wide = WIDE
    def inner = Inner.new.tag
    def made = MADE
  end
  class Base
    ROOT = 9
  end
  class Leaf < Base
  end
end
ShapeAlias = Geo::Shape
class ShapeAlias
  SIDES = 3
  include Limits
  class Inner
    TAG = "inner"
    def tag = TAG
  end
end
ShapeAlias::EDGES = 4
ShapeAlias.include Widths
ShapeAlias.const_set(:MADE, 5)
LeafAlias = Geo::Leaf
class LeafAlias
  def root = ROOT
end
s = Geo::Shape.new
p s.sides, s.edges, s.depth, s.wide, s.inner, s.made
p Geo::Leaf.new.root

class Round < ShapeAlias
  def all = SIDES + EDGES
end
p Round.new.all

# A singleton class opened inside the alias's body, or on the alias, is the
# singleton class of the class it names.
module Press
  class Roller; end
  class Feeder
    SIZE = 1
    class Gear; TEETH = 2; end
  end
end
RollerAlias = Press::Roller
class RollerAlias
  class << self
    SIZE = 11
    class Gear; TEETH = 12; end
  end
end
class << RollerAlias
  SPEED = 13
end
class Press::Roller
  class << self
    def size = SIZE
    def teeth = Gear::TEETH
    def speed = SPEED
  end
end
p Press::Roller.size, Press::Roller.teeth, Press::Roller.speed
