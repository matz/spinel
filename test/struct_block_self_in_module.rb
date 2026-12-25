module Geo
  Point = Struct.new(:x) do
    p name
    def where = self.class.name
  end
end
p Geo::Point.new(1).where
