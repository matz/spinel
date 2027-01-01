# Array#fill takes a length that converts by to_int, of a known class too.
class Two
  def to_int = 2
end

class No
end

p [1, 2, 3].fill(0, 1, Two.new)
p [1, 2, 3].fill(0, Two.new, Two.new)
p ["a", "b", "c"].fill("z", 0, Two.new)
p [1.5, 2.5, 3.5].fill(0.5, -1, Two.new)
p [1, "b", nil].fill(:x, nil, Two.new)
p [1, 2, 3].fill(1, Two.new) { |i| i * 10 }

begin
  [1, 2, 3].fill(0, 0, No.new)
rescue TypeError => e
  puts e.message
end

# (the lengths that worked)
n = ARGV.empty? ? nil : 1
p [1, 2, 3].fill(0, 1, 1), [1, 2, 3].fill(0, 1, nil), [1, 2, 3].fill(0, 1, n), [1, 2, 3].fill(0, 1, [1, nil][0])
begin
  [1, 2, 3].fill(0, 0, 2**70)
rescue RangeError, ArgumentError => e
  p e.class
end
