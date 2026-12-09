# A yielding method only a subclass defines, called on a method's answer
# declared as the base class: the class switch on the boxed receiver runs
# the subclass's method, with a block, with arguments, or without a block.
# A class with no such method still raises NoMethodError.
def t
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

class Base
  def initialize(o) = @o = o
  attr_reader :o
end

class Mid < Base
  def by_self = yield(self)
  def with_arg(n) = yield(n * @o)
  def maybe = block_given? ? yield(1) : :none
  def two = yield(:mid)
end

class Other < Base
  def two = yield(:other)
end

class Deep < Mid
  def two = yield(:deep)
end

class Leaf < Base
end

# @rbs (Integer) -> Base
def mk(i) = [Leaf.new(1), Mid.new(2), Other.new(3), Deep.new(4)][i]

t { mk(1).by_self { |d| d.o } }
t { mk(1).with_arg(3) { |v| v + 1 } }
t { mk(3).with_arg(2) { |v| v } }
t { mk(1).maybe }
t { mk(1).maybe { |v| v + 10 } }
t { [1, 2, 3].map { |i| mk(i).two { |s| s } } }
x = mk(1)
t { x.with_arg(2) { |v| v } }
x = mk(2)
t { x.two { |v| v } }
t { mk(0).with_arg(1) { |v| v } }
t { mk(0).two { |v| v } }

# blocks that read and write the locals around the call
k = 100
t { mk(1).with_arg(3) { |v| v + k } }
r = []
t { mk(2).two { |s| r << s }; r }
t { mk(0).two { |s| r << s }; r }
def go(i, n) = mk(i).with_arg(3) { |v| v + n }
t { go(1, 5) }

# a block that returns from the method around the call
def ret(i)
  mk(i).with_arg(3) { |v| return v * 2 }
  :after
end
t { ret(1) }
t { ret(0) }

class Box
  def initialize(x) = @x = x
  # @rbs () -> Base
  def x = @x
end
def via(bx)
  bx.x.with_arg(4) { |v| return v }
  :after
end
t { via(Box.new(Mid.new(2))) }

# a block's `return` of its parameter, in a method that yields too: one
# subclass defines the method, then several
def ry(i)
  yield
  mk(i).with_arg(3) { |v| return v }
  :after
end
t { ry(1) { } }
def rs(i)
  yield
  mk(i).two { |s| return s }
  "after"
end
t { [1, 2, 3].map { |i| rs(i) { } } }

# a name the builtin the base class stands on answers (a Hash, an Array or
# a String subclass's each / each_char): a class without its own runs the
# builtin, and the block takes the builtin's values
class HBase < Hash; end
class HMid < HBase
  def each = yield(size * 7)
end
class HLeaf < HBase; end
# @rbs (Integer) -> HBase
def hmk(i)
  h = [HLeaf.new, HMid.new][i]
  h["k"] = "v"
  h
end
t { out = []; hmk(0).each { |k, v| out << k }; out }

class ABase < Array; end
class AMid < ABase
  def each = yield(size * 7)
end
class ALeaf < ABase; end
# @rbs (Integer) -> ABase
def amk(i)
  a = [ALeaf.new, AMid.new][i]
  a << "x" << "y"
  a
end
t { out = []; amk(0).each { |v| out << v }; out }

class SBase < String; end
class SMid < SBase
  def each_char = yield(size * 7)
end
class SLeaf < SBase; end
# @rbs (Integer) -> SBase
def smk(i) = [SLeaf.new("ab"), SMid.new("cd")][i]
t { out = []; smk(0).each_char { |v| out << v }; out }

# the name of a private Kernel function (select): no receiver's call
# reaches it, so the subclass's method runs, and a class without one
# raises NoMethodError
class KBase
  def initialize(o) = @o = o
end
class KMid < KBase
  def select = yield(@o * 3)
end
class KLeaf < KBase; end
# @rbs (Integer) -> KBase
def kmk(i) = [KLeaf.new(1), KMid.new(2)][i]
t { kmk(1).select { |v| v + 1 } }
t { kmk(0).select { |v| v } }
