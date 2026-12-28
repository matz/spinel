# a program's method, or class, whose C name would be a runtime function's or type's
class Object
  def scan(r) = [:obj, r]
  def ivars = [:ivars]
end
class String
  def setbyte(i, v) = [:set, i, v]
  def uplus = :uplus
end
class Thread
  def current = :cur
  def list_count = :lc
end
class Fiber
  def alive = :al
  def storage_key = :sk
end
class Loud
  def ivars = [:loud, super]
end

p Object.new.scan(1), Object.new.ivars
p "ab".setbyte(0, 1), "ab".uplus
p Thread.current.current, Thread.current.list_count
f = Fiber.new { 1 }
p f.alive, f.storage_key
x = [Thread.current, "s", 1][0]
p x.list_count
p ["s", 1][0].uplus
p Thread.current.method(:current).call
p "s".send(:setbyte, 1, 2)
p Loud.new.ivars

class CondVar
  attr_reader :a
  def initialize = @a = [1]
  def new_signal = 2
  def pool_recycle = 3
end
class SymArray
  def inspect = "mine"
end
class ObjRange
  def initialize = @a = 4
  attr_reader :a
end
class Foo
  def pool_recycle = 5
end
c = CondVar.new
p c.a, c.new_signal, c.pool_recycle
p [SymArray.new, SymArray.new]
p ObjRange.new.a, Foo.new.pool_recycle
class Pooled
  attr_reader :pool, :pool_max
  def initialize(n) = (@pool = [n]; @pool_max = n)
  def pool_head = 6
  def pool_count = 7
  def pool_pops = 8
end
w = Pooled.new(9)
p w.pool, w.pool_max, w.pool_head, w.pool_count, w.pool_pops
