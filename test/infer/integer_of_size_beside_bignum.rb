# Integer() of a size stays an Integer in a program that makes a Bignum
# elsewhere: bytesize answers a word, and every `bytes` the boxed entry can
# reach is a String's Array or the Integer the entry was made with. A `cost`
# that is a Bignum is still answered as one.
Entry = Struct.new(:value, :bytes)
class Sizes
  attr_reader :total
  def initialize
    @entries = {}
    @total = 0
  end
  def add(key, value)
    size = Integer(value.bytesize)
    @entries[key] = Entry.new(value, size)
    @total += size
  end
  def drop
    _, entry = @entries.shift
    @total -= Integer(entry.bytes)
  end
end
class Sized
  def initialize(n) = @n = n
  def bytesize = @n
end
class Big
  def length = 1180591620717411303424
end
class Costs
  attr_reader :total
  def initialize = @total = 0
  def add(value) = @total += Integer(value.length)
end
sizes = Sizes.new
sizes.add("a", "hello")
sizes.add(1, Sized.new(7))
sizes.drop
p sizes.total
costs = Costs.new
["ab", Big.new].each { |v| costs.add(v) }
p costs.total
