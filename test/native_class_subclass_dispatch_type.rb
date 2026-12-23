# A call on a base class answered by its subclasses' methods, in a program
# that also makes an IO::Buffer: a native class is a candidate of every
# boxed call (its methods are the package's), and the class facts filtered
# the candidates with a test that never rules a native class out, so the
# Buffer stayed an arm of `h.m.flags` and its answer was typed poly though
# both subclasses answer an Array of Integers and no Buffer reaches `h.m`.
class Base
  def initialize(n) = @n = n
end

class Ints < Base
  #: () -> Array[Integer]
  def flags = [1, 2]
end

class Pair < Base
  #: () -> Array[Integer]
  def flags = [3]
end

class Holder
  # @rbs @m: Base

  # @rbs m: Base
  # @rbs return: void
  def initialize(m) = @m = m

  #: () -> Base
  def m = @m
end

def flag_count(h)
  fl = h.m.flags
  fl.length
end

buf = IO::Buffer.new(8)
p buf.size
p flag_count(Holder.new(Ints.new(1))) + flag_count(Holder.new(Pair.new(2)))
