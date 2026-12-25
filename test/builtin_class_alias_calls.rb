# A builtin class by a constant alias: its class methods, as by its own name.
RangeAlias = Range
ArrayAlias = Array
HashAlias = Hash
StringAlias = String
IntegerAlias = Integer
TimeAlias = Time
ComplexAlias = Complex
RandomAlias = Random
ProcAlias = Proc
StructAlias = Struct
DataAlias = Data
ClassAlias = Class
ModuleAlias = Module
Chain = RangeAlias

p RangeAlias.new(1, 3), RangeAlias.new(1, 3, true), RangeAlias.new("a", "c").to_a, Chain.new(4, 5)
p ArrayAlias[1, "b"], ArrayAlias.try_convert([1]), ArrayAlias.new(2) { |i| i * 2 }
p HashAlias[1, 2], HashAlias[[[3, 4]]], HashAlias.try_convert({ 1 => 2 }), HashAlias.new(5)[0]
p StringAlias.try_convert("a"), IntegerAlias.try_convert(3), IntegerAlias.sqrt(17)
p ComplexAlias.rect(1, 2), ComplexAlias.polar(1, 0)
p ProcAlias.new { |a| a + 1 }.call(1), TimeAlias.at(3).to_i, RandomAlias.new(1).seed
["a", nil].size.then { |n| p RangeAlias.new(0, n).to_a }

# a record or a class made by the alias
Point = StructAlias.new(:x, :y) { def sum = x + y }
Pair = StructAlias.new(:a, keyword_init: true)
Fact = DataAlias.define(:v)
class Wide < StructAlias.new(:z)
  def twice = z * 2
end
p Point.new(1, 2).sum, Point.new(1, 2), Pair.new(a: 3).a, Fact.new(v: 4), Wide.new(5).twice
p Point.new(1, 2).is_a?(StructAlias), Fact.is_a?(ClassAlias), 1.instance_of?(IntegerAlias)
Base = ClassAlias.new { def hi = "hi" }
Sub = ClassAlias.new(Base) { def hi = super + "!" }
Mix = ModuleAlias.new { def m = 7 }
class Sub; include Mix; end
p Sub.new.hi, Sub.new.m, Sub.superclass, Mix.is_a?(ModuleAlias)

# the aliases of a module, inside it and by path
module Shapes
  Span = Range
  List = RangeAlias
  Rand = Random
  Clock = Time
  def self.span = Span.new(1, 2)
  module Inner
    Bag = Hash
    def self.span = Span.new(3, 4)
    def self.bag = Bag[1, 2]
  end
end
p Shapes.span, Shapes::Inner.span, Shapes::Inner.bag, Shapes::Inner::Bag[3, 4]
p Shapes::Span.new(5, 6), Shapes::List.new(7, 8), ::Shapes::Span.new(9, 10), Object::RangeAlias.new(1, 1)
p Shapes::Rand.new(1).seed, Shapes::Clock.at(5).to_i

# the methods the program gives the class
class Range
  def twice = to_a * 2
  def self.single(a) = new(a, a)
end
p RangeAlias.new(1, 2).twice, RangeAlias.single(3)

begin
  RangeAlias.nope
rescue NoMethodError => e
  puts e.message
end
def message = (yield; "none") rescue $!.message
p message { IntegerAlias.sqrt("a") }, message { Integer.sqrt(:a) }, message { Integer.sqrt([]) }
p message { Integer.sqrt(nil) }, message { Integer.sqrt(true) }, message { Integer.sqrt({}) }
