# A subclass with no initialize of its own runs the one it inherits: a
# Forest whose Class object goes through Fiber storage reaches `k.new`,
# so Base#initialize takes the Ptr too, though Base's own Class value
# reaches no `new`.
class Ptr; def initialize(a) = @a = a; def v = @a * 100; end
class Foo; def initialize(a) = @a = a; def v = @a + 1; end
class Base; def initialize(n) = @n = n; def show = @n.v; end
class Forest < Base; end
p Base.new(Foo.new(1)).show
def mk(k) = k.new(Ptr.new(5))
Fiber[:k] = Forest
p mk(Fiber[:k]).show
