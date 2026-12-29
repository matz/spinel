# A method_missing defined after the first calls answers only the calls that run once its def has: before it, a call that
# finds no method raises NoMethodError, on a value known only at run time and past an undef or a removal too.
class Bag
  attr_accessor :size
  def foo = 1
  def many(a, *r, k: 0) = [a, r, k]
  def each = yield(1)
end
class Undefs < Bag; end
class Below < Undefs; end
class Removes
  def foo = 2
end
class Lacks; end
class Mixes < Bag; end
class Twice < Bag; end
class Closes < Bag
  def foo = 3
end
class Typed < Bag
  def bare = foo
  def by_self = self.foo
end
TYPED = Typed.new

def answer
  yield
rescue NameError => e
  [e.class, e.message[/\w+ (local variable or )?method '\w+=?'/]]
end
# (a private method of every object, which a removal of a class's own uncovers)
def foo(v) = answer { v.foo }
def ask_many(v) = answer { v.many(1, 2, k: 3) }
def walk(v) = answer { v.each { |x| x + 1 } }
def write(v) = answer { v.size = 3; v.size }
def go
  [Bag, Undefs, Below, Removes, Lacks, Mixes, Twice, Closes].each do |k|
    p [k, foo(k.new), ask_many(k.new), walk(k.new), write(k.new)]
  end
  p foo(nil), foo([]), [answer { TYPED.foo }, answer { TYPED.bare }, answer { TYPED.by_self }]
end
go
class Undefs
  undef_method :foo, :many
  undef each
end
class Removes
  remove_method :foo
end
class Mixes
  undef foo
end
class Twice
  undef foo
end
class Closes
  private :foo
end
class Typed
  undef foo
end
go
module Answers
  def method_missing(name, *args, **opts)
    [name, args, opts, block_given? ? yield(10) : nil]
  end
  def respond_to_missing?(*) = true
end
class Undefs
  def method_missing(name, *args, **opts) = [:undefs, name, args, opts]
  def respond_to_missing?(*) = true
end
class Removes
  def method_missing(name, *args) = name == :foo ? [:removes, args.size] : super
  def respond_to_missing?(name, priv = false) = name == :foo
end
class Twice
  def method_missing(name, *args) = [:first, name]
  def respond_to_missing?(*) = true
end
class Closes
  def method_missing(name, *args) = [:closes, name]
  def respond_to_missing?(*) = true
end
class Typed
  def method_missing(name, *args) = [:typed, name]
  def respond_to_missing?(*) = true
end
go
class Lacks
  include Answers
end
class Mixes
  include Answers
end
class Twice
  def method_missing(name, *args) = [:second, name]
end
go
class Undefs
  undef method_missing
end
go
