class Object; def o(x = 1) = [:obj, x]; end
module Geo
  class Range
    def initialize(a) = @a = a
    def o(x = 2) = [:georange, x]
  end
end
p Geo::Range.new(1).o
p (1..2).o
