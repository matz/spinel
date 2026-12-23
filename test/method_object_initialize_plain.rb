# A Method of a plain object's initialize: its arity, its call (which runs
# the body again on the same object), and its answer
class K
  def initialize = (@x = 1)
  def x = @x
end
k = K.new
m = k.method(:initialize)
p m.arity
p m.name
p m.owner
p m.call
p k.x

class P
  attr_reader :a, :b
  def initialize(a, b = 2)
    @a = a
    @b = b
    "done"
  end
end
o = P.new(1)
im = o.method(:initialize)
p im.arity
p im.call(5, 6)
p [o.a, o.b]
p im.call(7)
p [o.a, o.b]
begin
  im.call
rescue ArgumentError => e
  puts e.message
end
p o.respond_to?(:initialize)
p o.respond_to?(:initialize, true)

class Q < P
  def initialize(a)
    super(a, a * 10)
  end
end
q = Q.new(3)
p q.method(:initialize).call(4)
p [q.a, q.b]
p P.instance_method(:initialize).bind_call(q, 8, 9)
p [q.a, q.b]
p q.method(:initialize).owner
