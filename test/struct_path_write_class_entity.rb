# The class of a path write of a Struct or Data class (`Geo::Point =
# Struct.new(:x)`, with a block or none, `::Top = Struct.new`) is made at
# the write, as the class of `Point = Struct.new(:x)` is, so a class under
# it is its constant wherever the header is written. A header under such
# a constant beside a class of the same leaf used to make one class of the
# two, named by the body it was written in (`M::Seg` for Geo::Line::Seg).

module Geo; end
Geo::Point = Struct.new(:x, :y) do
  def sum = x + y
end
Geo::Pair = Data.define(:l, :r)
Geo::Line = Struct.new(:a, :b, keyword_init: true)
::Top = Struct.new(:v)
module M
  class Geo::Point::Helper
    def call = "point helper"
  end
  class Helper
    def call = "m helper"
  end
  module Geo::Pair::Tools
    def self.swap(p) = Geo::Pair.new(l: p.r, r: p.l)
  end
  class Top::Part
    def w = :part
  end
  def self.h = Helper.new.call
end
class Geo::Line::Seg
  def initialize(l) = @l = l
  def len = @l.b - @l.a
end
class Seg; def w = :top_seg; end
module Geo
  class Point
    def label = "point #{x}"
    class Inner
      def w = Helper.new.call
    end
  end
  def self.bare = (Helper.new.call rescue :none)
end
class Geo::Point::Helper
  def more = :more
end
pt = Geo::Point.new(1, 2)
p pt.sum, pt.label, Geo::Point::Inner.new.w, M.h, Geo.bare
p Geo::Pair::Tools.swap(Geo::Pair.new(l: 1, r: 2)).l, Top::Part.new.w, Top.new(3).v
p Geo::Line::Seg.new(Geo::Line.new(a: 2, b: 9)).len, Seg.new.w
p Geo::Point.name, Geo::Pair.name, Geo::Line.name, Top.name
p Geo::Point::Helper.name, Geo::Pair::Tools.name, Geo::Line::Seg.name, Top::Part.name, M::Helper.name, Seg.name
p Geo::Point.const_defined?(:Helper), Geo::Line.const_defined?(:Seg), defined?(Helper), defined?(Geo::Helper), defined?(M::Part)
p Geo::Point.members, Geo::Pair.members, Geo::Line.members, pt.to_a, pt == Geo::Point.new(1, 2), pt.inspect
p Geo.constants.sort, Geo::Point.ancestors.include?(Struct), Geo::Pair.new(l: 1, r: 2).to_h

module Net2; end
Net2::Line = Struct.new(:a, :b)
module M
  class Net2::Line::Seg
    def w = :line_seg
  end
  class Seg
    def w = :m_seg
  end
end
p Net2::Line::Seg.new.w, M::Seg.new.w, Net2::Line::Seg.name, M::Seg.name
