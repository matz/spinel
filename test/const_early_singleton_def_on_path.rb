# A def on a path of the program's own (`def (Geo::Point).to_s`) changes no
# builtin, so a constant assigned later still needs no "assigned yet?" test.
module Geo
  class Point
    def scale = CESP_K
  end
end

def (Geo::Point).to_s = "pt"

CESP_REC = Struct.new(:a)
CESP_K = 1 << 4
puts "#{Geo::Point.new.scale} #{Geo::Point} #{CESP_REC.new(2).a}"
