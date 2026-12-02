# A constant path whose head names a nested module of the reading class
# (Item::Outer) is looked up in that module and its ancestors only: a
# top-level module of the same name does not answer it.
module Outer
  class Inner
    def self.hi = "top inner"
  end
  TOPV = 7
  module Deep; class Leaf; end; end
end

class Item
  module Outer
    LABEL = "local"
  end

  def self.value
    Outer::Inner.name
  rescue NameError => e
    e.message
  end

  def self.call_through
    Outer::Inner.hi
  rescue NameError => e
    e.message
  end

  def self.defined_inner = defined?(Outer::Inner).inspect

  def self.topv
    Outer::TOPV
  rescue NameError => e
    e.message
  end

  def self.deep
    Outer::Deep::Leaf
  rescue NameError => e
    e.message
  end

  def self.root = ::Outer::Inner.name
  def self.label = Outer::LABEL
end

# a scope that reaches the member through an ancestor still finds it
module Mixin
  class Part; end
end
class Holder
  include Mixin
end
class Sub < Holder; end
class Other
  module Holder; end
  def self.part
    Holder::Part
  rescue NameError => e
    e.message
  end
end

p Item.value
p Item.call_through
p Item.defined_inner
p Item.topv
p Item.deep
p Item.root
p Item.label
p Outer::Inner.hi
p Outer::TOPV
p Sub::Part
p Holder::Part
p Other.part
