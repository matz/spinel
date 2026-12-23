# An object read back through a local that may also hold a lambda: the
# local is boxed and nothing bounds the classes it may hold. Its inspect
# lists only the ivars the object has assigned, as a typed one's does.
class P
  def initialize(x) = @x = x
  ARGV.size > 99 && (attr_accessor :a)
end
a = P.new(1)
puts a.inspect.sub(/0x\h+/, "X")
a = ->(v) { v } if ARGV.size > 99

class Q
  def initialize = @q = 1
  def later = @r = 3
end
q = Q.new
puts q.inspect.sub(/0x\h+/, "X")
q.later
puts q.inspect.sub(/0x\h+/, "X")
q = ->(v) { v } if ARGV.size > 99
