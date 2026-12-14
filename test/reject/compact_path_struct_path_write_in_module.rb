# A compact path under a constant a path write gives a Struct class (`Geo::Point
# = Struct.new`), written in another module beside a class of the same leaf,
# is Geo::Point::Helper in CRuby. The class of a path write is not made
# where the scope walk reaches the write, so the compiler has no class to
# place the header under, and refuses the program.
# spinel: reject-compact-path: a constant that holds a Struct or Data class, is not supported here
module Geo; end
Geo::Point = Struct.new(:x)
module Geo
  module Tools
    class Point::Helper
      def call = "point helper"
    end
    class Helper
      def call = "tools helper"
    end
  end
end
puts Geo::Point::Helper.new.call, Geo::Tools::Helper.new.call, Geo::Point::Helper.name
