# spinel: share
# An `Object#==` defined later in the file must not run for nil receivers on
# earlier lines (Struct, Data, and Exception subclasses).

class Row < Struct.new(:v); end
class Spot < Data.define(:v); end
class Oops < StandardError; end

def cmp_row(x) = [x == nil, x != nil]
def cmp_spot(x) = [x == nil, x != nil]
def cmp_oops(x) = [x == nil, x != nil]

p cmp_row(nil), cmp_row(Row.new(1))
p cmp_spot(nil), cmp_spot(Spot.new(v: 1))
p cmp_oops(nil), cmp_oops(Oops.new("a"))

class Object
  def ==(o) = raise("not yet")
end
puts "done"
