# As native_class_subclass_dispatch_type.rb, with no RBS: the field holds
# the two subclasses' join, and an IO::Buffer elsewhere in the program typed
# the subclasses' answer to `flags` on it poly.
class Base
  def initialize(n) = @n = n
end

class Ints < Base
  def flags = [1, 2]
end

class Pair < Base
  def flags = [3]
end

class Holder
  attr_reader :m

  def initialize(m) = @m = m
end

def flag_count(h)
  fj = h.m.flags
  fj.length
end

buf = IO::Buffer.new(8)
p buf.size
p flag_count(Holder.new(Ints.new(1))) + flag_count(Holder.new(Pair.new(2)))
