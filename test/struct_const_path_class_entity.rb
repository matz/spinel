# A class under a constant that holds a Struct or Data class (`class
# Geo::Point::Helper` where `Point = Struct.new`) is that class's constant
# wherever the header is written: in another module, before or after a
# `class Point` body, through an alias of the constant. A class of the same
# leaf elsewhere is another class.

module Geo
  Point = Struct.new(:x, :y) do
    def sum = x + y
  end
  Pair = Data.define(:l, :r)
end
module Other
  class Geo::Point::Helper
    def call = "geo point helper"
  end
  module Geo::Pair::Tools
    def self.swap(p) = Geo::Pair.new(l: p.r, r: p.l)
  end
  class Helper
    def call = "other helper"
  end
  def self.h = Helper.new.call
end
class Geo::Point::Helper
  def more = :more
end
module Geo
  class Point
    def helper = Helper.new
    class Inner
      def w = Helper.new.call
    end
  end
  def self.bare = (Helper.new.call rescue :none)
end
h = Geo::Point::Helper.new
p h.call, h.more, Other.h, Other::Helper.new.call, Geo.bare
p Geo::Point.new(1, 2).sum, Geo::Point.new(1, 2).helper.call, Geo::Point::Inner.new.w
p Geo::Pair::Tools.swap(Geo::Pair.new(l: 1, r: 2)).l
p Geo::Point::Helper.name, Geo::Pair::Tools.name, Other::Helper.name
p Geo::Point.const_defined?(:Helper), Geo::Point.constants.sort, Other.constants.sort
p defined?(Helper), defined?(Geo::Helper), defined?(Other::Helper), defined?(Geo::Point::Helper)
p Geo::Point::Helper.new.is_a?(Other::Helper), Other::Helper.new.is_a?(Geo::Point::Helper)
P2 = Struct.new(:v)
Q2 = P2
class Q2::Sub
  def w = :sub
end
p P2::Sub.new.w, Q2::Sub.name
class P3 < Struct.new(:v); end
class P3::Sub
  def w = :p3sub
end
class Sub; def w = :top; end
p P3::Sub.new.w, Sub.new.w, P2::Sub.new.w, P3::Sub.name
