require_relative "objcopy"
class Entry
  attr_accessor :value
  def initialize
    @value = [1]
  end
end
entry = Entry.new.freeze
d = ObjCopy.duplicate(entry)
p d.equal?(entry), d.frozen?, d.value.equal?(entry.value)
d.value = [2]
p d.value, entry.value
c = ObjCopy.copy(entry)
p c.equal?(entry), c.frozen?, c.value.equal?(entry.value)
p ObjCopy.duplicate("x".freeze).frozen?, ObjCopy.copy("x".freeze).frozen?
p ObjCopy.duplicate([1, 2]), ObjCopy.copy({a: 1}), ObjCopy.copy(5)
a = [3].freeze
p ObjCopy.copy(a).frozen?, ObjCopy.duplicate(a).frozen?
class Marked
  attr_reader :kind
  def initialize_dup(other)
    @kind = :dup
  end
  def initialize_clone(other)
    @kind = :clone
  end
end
m = Marked.new
p ObjCopy.duplicate(m).kind, ObjCopy.copy(m).kind
class OverrideCopy
  def dup = :other
  def clone = :other
end
o = OverrideCopy.new
p ObjCopy.duplicate(o).class, ObjCopy.copy(o).class
Pair = Data.define(:a, :b)
pair = Pair.new([1], 2)
d = ObjCopy.duplicate(pair)
p d, d.frozen?, d.equal?(pair), ObjCopy.copy(pair).frozen?
Item = Struct.new(:a)
p ObjCopy.duplicate(Item.new(1).freeze).frozen?, ObjCopy.copy(Item.new(1).freeze).frozen?
one = Entry.new
def one.only_here = 1
d = ObjCopy.duplicate(one)
p d.respond_to?(:only_here), d.class, d.value, ObjCopy.copy(one).only_here
class Refuses
  def initialize_copy(other) = raise(ArgumentError, "no copy")
end
2.times do
  ObjCopy.duplicate(Refuses.new)
rescue ArgumentError => e
  p e.message
end
buffer = IO::Buffer.new(8)
buffer.set_string("one")
d, c = ObjCopy.duplicate(buffer), ObjCopy.copy(buffer)
buffer.set_string("two")
p d.get_string(0, 3), c.get_string(0, 3)
buffer.free
200.times { ObjCopy.duplicate(IO::Buffer.new(8)) }
GC.start
p d.get_string(0, 3), c.get_string(0, 3)
error = RuntimeError.new("text").freeze
d = ObjCopy.duplicate(error)
p d.equal?(error), d.frozen?, d.message, ObjCopy.copy(error).equal?(error), ObjCopy.copy(error).frozen?
class Watched
  attr_reader :seen
  def initialize_copy(other) = @seen = [respond_to?(:only_here), other.respond_to?(:only_here)]
end
watched = Watched.new
def watched.only_here = 1
def watched.initialize_dup(other) = raise("singleton hook")
p ObjCopy.duplicate(watched).seen, ObjCopy.copy(watched).seen
class Failure < StandardError
  attr_accessor :code
end
failure = Failure.new("own")
failure.code = 4
[ObjCopy.duplicate(failure), ObjCopy.copy(failure)].each do |f|
  raise f
rescue Failure => e
  p e.class, e.message, e.code, e.equal?(failure)
end
