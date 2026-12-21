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

# nested plain begins
class Nested < Item
  begin begin attr_reader :label end end
  def initialize(label) = @label = label
end
p Nested.new("nested").show

# a begin with a mixin beside one with a reader: the reader's still counts
module Extra; def extra = :extra; end
class Beside < Item
  begin include Extra end
  begin attr_reader :label end
  def initialize(label) = @label = label
end
p Beside.new("beside").show, Beside.new("b").extra

# a mixin call inside a def in the begin runs when the def does, not here
class InDef < Item
  begin
    attr_reader :label
    def self.later = include(Extra)
  end
  def initialize(label) = @label = label
end
p InDef.new("indef").show

# a begin last in a body whose value is dropped
class LastReader < Item
  def initialize(label) = @label = label
  begin attr_reader :label end
end
p LastReader.new("last").show

# The reader last in a class that is itself last in a begin, a module body or an if arm
class NItem
  def label = "Item"
end
begin
  class NestLast < NItem
    def initialize(l) = @label = l
    begin
      attr_reader :label
    end
  end
end
module NestOuter
  class NestMod < NItem
    def initialize(l) = @label = l
    begin
      attr_reader :label
    end
  end
end
if ARGV.empty?
  class NestIf < NItem
    def initialize(l) = @label = l
    begin
      attr_reader :label
    end
  end
end
p NestLast.new("last").label, NestOuter::NestMod.new("mod").label, NestIf.new("if").label
