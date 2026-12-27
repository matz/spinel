# A constant's operator write answers the new value wherever Ruby reads it: as an argument, in a string, an array or
# a condition, at the end of a block, and as the operand of another write.
TOTAL = 1
p (TOTAL += 1), TOTAL
kept = [TOTAL, (TOTAL += 2), TOTAL]
p kept
p TOTAL + (TOTAL += 1)
puts "now #{TOTAL *= 2}"
add = -> { TOTAL += 1 }
p add.call, add.call, TOTAL
p [1, 2].map { |i| TOTAL += i }
begin
  p (TOTAL += Integer("none"))
rescue ArgumentError
  p TOTAL
end
p ARGV[5] && (TOTAL += 1), TOTAL
TEXT = "a"
puts (TEXT += "b"), TEXT
HALF = 1
p (HALF += 0.5)
class Part
  LIST = [1]
  p (LIST += [2])
  more = LIST.size > 5 ? 0 : (LIST |= [2, 3])
  p more, LIST
  def list = LIST
end
p Part.new.list, Part::LIST
module Outer
  WIDTH = 3
  class Inner
    WIDTH = 2
    p (WIDTH **= 3)
  end
  p (WIDTH <<= 2), Inner::WIDTH
end
class Sealed
  LIMIT = 1
  freeze
  begin
    p (LIMIT += 1)
  rescue FrozenError => e
    puts e.message
  end
  p LIMIT
end
