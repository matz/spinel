# A compact path under a constant a path write gives a Struct class
# (`Geo::Point = Struct.new`), written in another module beside a class of
# the same leaf, is Geo::Point::Helper as in CRuby. The compiler used to
# refuse the program.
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
