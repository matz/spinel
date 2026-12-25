# A class below String, Array, Hash, Range or Time, held in a value that
# may also be nil or another object, makes its instances by the builtin's
# maker, as a call on its constant does.
class Row < String; end
class Bag < Array; end
class Tbl < Hash; end
class Span < Range; end
class Stamp < Time; end

k = Row
k = nil if ARGV.size > 99
v = k.new("text")
p [v.class, v]

k = Bag
k = nil if ARGV.size > 99
v = k.new(2)
p [v.class, v]
v = k[1, 2]
p [v.class, v]

k = Tbl
k = nil if ARGV.size > 99
v = k.new(0)
p [v.class, v[:x]]
v = k[1, 2]
p [v.class, v]

k = Span
k = nil if ARGV.size > 99
v = k.new(2, 4)
p [v.class, v]
puts "#{k.new(1, 3)}"

k = Stamp
k = nil if ARGV.size > 99
p k.at(0).utc.year
p k.now.class

class Holder
  def initialize = @k = Stamp
  def year = @k.at(0).utc.year
end
p Holder.new.year

def pick(i) = [Row, Bag, Span, 5][i]
v = pick(0).new("ab")
p [v.class, v]
v = pick(1)[3, 4]
p [v.class, v]
v = pick(2).new(1, 4)
p [v.class, v]
begin
  pick(3).new
rescue NoMethodError => e
  p e.name
end
