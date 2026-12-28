# A class_eval of a fixed text of definitions on a class the source names, and
# on each class of a literal list, defines the methods on that class, as one
# with a block does.
class Size
  attr_reader :base
  def initialize(of, base:) = (@of, @base = of, base)
  def to_s = "#{@of.class}:#{@base}"
end

module Shapes
  class Base; def area = 0; end
  class Dot < Base; end
  class Box < Base
    class Lid < Base; end
  end
  Ring = Class.new(Base)
  Extent = Size

  [
    Dot,
    Box::Lid,
    Ring,
  ].each do |klass|
    klass.class_eval <<-RUBY, __FILE__, __LINE__ + 1
      def extent
        Extent.new(self, base: 1)
      end

      def area
        super + [1, 2].map { |x| x + 1 }.sum
      end
    RUBY
  end

  [Dot].each do |k|
    k.class_eval <<~RUBY
      def sides
        0
      end
    RUBY
  end

  [Box].each { |k| k.class_eval { def extent = Extent.new(self, base: 4) } }
end
puts Shapes::Dot.new.extent, Shapes::Box::Lid.new.extent, Shapes::Box.new.extent
p Shapes::Dot.new.sides, Shapes::Dot.new.area, Shapes::Box.new.area, Shapes::Box::Lid.new.area, Shapes::Ring.new.area

Shapes::Box.class_eval "def to_s = 'box'"
Shapes::Box.module_eval "def lid=(v)\n@lid = v\nend\ndef lid = @lid"
b = Shapes::Box.new
b.lid = 3
puts b, b.lid

# a constant of the module around the class
module Outer
  UNIT = :outer
  class Own; UNIT = :own; end
  class Plain; end
  Plain.class_eval "def unit = UNIT"
end
p Outer::Plain.new.unit
