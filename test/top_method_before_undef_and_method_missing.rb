# A class undefines a top-level method's name and gets a method_missing later: a call made before either runs
# the top-level method, or the superclass's once that is there, and only a later one is method_missing's.
def answer
  yield
rescue NameError, ArgumentError => e
  [e.class, e.message]
end
def foo(v, k: 0) = [:top, v, k, block_given? ? yield(v) : nil]
class Base
end
class Other < Base
  def method_missing(name, *args) = [:other, name, args]
  def respond_to_missing?(*) = true
  def bare = foo(4, k: 1) { |x| x + 1 }
end
class Typed < Base
  def bare = foo(1, k: 2)
  def blk = foo(1) { |x| x * 10 }
  def splat(*a) = foo(*a)
  def by_send = send(:foo, 5)
end
OBJ = [Typed.new, Other.new]
def go
  p([answer { OBJ[0].foo(3) }, answer { OBJ[0].bare }, answer { OBJ[0].blk }, answer { OBJ[0].splat(7) }, answer { OBJ[0].by_send }])
  p([answer { OBJ[1].foo(3) }, answer { OBJ[1].bare }])
  p(OBJ.map { |o| answer { o.foo(1) } })
end
go
class Base
  def foo(v, k: 0) = [:base, v, k]
end
go
class Typed
  undef foo
end
go
class Typed
  def method_missing(name, *args, **kw) = [:typed, name, args, kw]
  def respond_to_missing?(*) = true
end
go

class Leaf < Base
  def bare = bar
  def one = bar(1)
  def by_self = self.bar(2)
end
def bar(v) = [:top_bar, v]
LEAF = Leaf.new
def go_leaf = p([answer { LEAF.bare }, answer { LEAF.one }, answer { LEAF.by_self }])
go_leaf
class Base
  def bar = 1
end
go_leaf
class Leaf
  undef bar
  def method_missing(name, *args) = [:leaf, name, args]
  def respond_to_missing?(*) = true
end
go_leaf
