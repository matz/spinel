# spinel: share
# nil in a variable that otherwise holds an object of a class whose `==` calls
# `super`, where the program gives Object an `==`: nil answers by Object's, also
# where the compare enters the class's method, as `===`, a `case` and a compare
# of a global do. An object answers by Array's, Hash's, Struct's or Data's.

class Object
  def ==(o) = equal?(o) || (nil? && :none.equal?(o))
end
class List < Array
  def ==(o) = super
end
class Table < Hash
  def ==(o) = super(o)
end
class Pair < Struct.new(:v)
  def ==(o) = super
end
class Point < Data.define(:v)
  def ==(o) = super(o)
end

def list(x) = p([x == nil, x != nil, x === nil, x == 7, x != 7, x === 7, (case nil when x then 1 end)])
def table(x) = p([x == nil, x != nil, x === nil, x == 7, x != 7, x === 7, (case nil when x then 1 end)])
def pair(x) = p([x == nil, x != nil, x === nil, x == :none, x != :none, x === :none, x === 7, (case nil when x then 1 end)])
def point(x) = p([x == nil, x != nil, x === nil, x == :none, x != :none, x === :none, x === 7, (case nil when x then 1 end)])
list(nil)
list(List.new)
table(nil)
table(Table.new)
pair(nil)
pair(Pair.new(1))
point(nil)
point(Point.new(v: 1))

# a global that nothing was assigned to, and an attribute
$list = List.new if ARGV.size > 9
$pair = Pair.new(1) if ARGV.size > 9
p [$list == nil, $list != nil, $list === nil, $list == 7, $list != 7]
p [$pair == nil, $pair != nil, $pair === nil, $pair == :none, $pair != :none, $pair === :none, $pair == 7]
class Holder
  attr_accessor :list, :pair
  def fill
    @list = List.new([1])
    @pair = Pair.new(1)
  end
end
h = Holder.new
p [h.list === nil, h.pair === nil, h.pair === :none, h.pair === 7]
h.fill
p [h.list === nil, h.pair === nil, h.pair === :none, h.pair === 7]
p [h.list === List.new([1]), h.list === [2], h.pair === Pair.new(1), h.pair === Pair.new(2)]
