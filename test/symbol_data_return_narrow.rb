# A Symbol held as data -- printed, kept in a local, a Hash key -- runs no
# method of its name, so a declared Array a method of that name pushes to
# keeps its unboxed layout. ffi's `{ int64: ..., double: ... }` type table
# kept boxed the Arrays methods named int64 and double appended to, whether
# or not a call reads the method's value.
class Item
  attr_reader :v

  #: (Integer v) -> void
  def initialize(v)
    @v = v
  end
end

class Graph
  # @rbs @inits: Array[Item]

  #: () -> void
  def initialize
    @inits = Array.new(0) { Item.new(0) }
  end

  #: (Integer v) -> void
  def int64(v)
    @inits << Item.new(v)
  end

  #: (Integer v) -> void
  def double(v)
    @inits << Item.new(v * 2)
  end

  #: () -> Integer
  def total
    t = 0
    @inits.each { |it| t += it.v }
    t
  end
end

TYPES = { int64: 8, double: 8 }
g = Graph.new
p g.int64(3).length
g.double(4)
held = :int64
p held
p :double
p TYPES[:int64]
puts g.total
