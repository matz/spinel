module Geo; end
Geo::P = 1
p Geo.constants.sort
if ARGV.empty? then Geo::L = 2 else :sym end
[1].each { Geo::E = 3 } if ARGV.size > 5
p Geo.constants.sort
class Other
  Geo::O = 4 if ARGV.size > 5
end
p Geo.constants.sort
if ARGV.size > 5 then Geo::Line = Struct.new(:a, :b) else :sym end
Geo::Pair = Data.define(:l, :r)
p Geo.constants.sort

module G
  p constants
  class A; end
  p constants
  B = Class.new
  p constants
  if ARGV.size > 5 then class C; end end
  if ARGV.size > 5 then S = Struct.new(:a) end
end
def list(m) = m.constants.sort
p list(G)
