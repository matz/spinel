# a plain begin in a class or module body declares what its statements declare
class Item
  def label = "Item"
  def show = label
end
class Crate < Item
  begin attr_reader :label end
  def initialize(label) = @label = label
end
p Crate.new("crate").label, Crate.new("c").show

module Greet
  begin
    def greet = "hi from #{name}"
  end
end
class Person
  include Greet
  begin
    attr_accessor :name
    private def secret = :s
  end
end
pr = Person.new
pr.name = "ann"
p pr.greet
p Person.private_method_defined?(:secret)

class Valued
  V = begin
    1 + 1
  end
  X = class Inner; begin; :inner_value; end; end
end
p Valued::V, Valued::X
