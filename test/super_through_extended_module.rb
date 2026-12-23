# super from a subclass's class method goes up through the superclass's own
# method to the module the superclass extends.
module Counted
  def count
    @n = 1
    "counted #{@n}"
  end
end

class Base
  extend Counted
  def self.count = "base " + super
end

class Child < Base
  def self.count = "child " + super
end

puts Child.count
puts Base.count

module Named
  def name_of = "named"
end

class Parent
  class << self
    include Named
  end
  def self.name_of = "parent " + super
end

class Kid < Parent
  class << self
    include Named
  end
  def self.name_of = "kid " + super
end

class Other < Parent
  extend Named
  def self.name_of = "other " + super
end

puts Kid.name_of
puts Other.name_of

# a superclass that extends through `send` leaves the subclass's repeat extend
# adding nothing
module Tag
  def tag
    @n = 1
    "tag #{@n}"
  end
end

class Root
  send(:extend, Tag)
  def self.tag = "root"
end

class Twig < Root
  extend Tag
  def self.tag = "twig " + super
end

class Leaf < Twig
  def self.tag = "leaf " + super
end

puts Leaf.tag, Twig.tag

# a subclass with no method of its own between two that have one
class Stem
  extend Tag
  def self.tag
    @t = 3
    "stem #{super} #{@t}"
  end
end

class Bough < Stem; end

class Bud < Bough
  def self.tag = "bud " + super
end

puts Bough.tag, Bud.tag
