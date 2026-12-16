# A compact path under a Struct constant, written in a module, is
# Point::Helper as in CRuby, not Geo::Helper: Point is written at the top
# level, not in Geo. A top-level Helper beside it is another class. The
# compiler used to refuse the program.
Point = Struct.new(:x)

module Geo
  class Point::Helper
    def call = "point helper"
  end
end

class Helper
  def call = "top helper"
end

puts Point::Helper.new.call
puts Helper.new.call
p Point::Helper.name, Helper.name, defined?(Geo::Helper), Point.const_defined?(:Helper)
