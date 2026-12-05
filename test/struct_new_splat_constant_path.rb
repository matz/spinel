# Struct.new and Data.define read their member names from a constant
# written as a path, `*Box::KEYS`, as they do from a bare `*KEYS`.
class Box
  KEYS = %i[x y].freeze
  Pt = Struct.new(*Box::KEYS)
end
p Box::Pt.new(1, 2).y
p Box::Pt.members

module Geo
  FIELDS = %i[lat lng]
  class Spot
    Loc = Data.define(*Geo::FIELDS)
  end
end
loc = Geo::Spot::Loc.new(lat: 1.5, lng: 2.5)
p loc.lng
p Geo::Spot::Loc.members
p Geo::FIELDS.size

# a path read outside the class body
Pair = Struct.new(*Box::KEYS, :z)
p Pair.new(3, 4, 5).to_a
