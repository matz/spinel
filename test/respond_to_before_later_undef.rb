# respond_to? and method_defined? asked before a later undef_method, undef or
# remove_method of the class's own method: the method is still there when the
# query runs, so the answer is true. After the undef runs, the answer is false.
# This holds for one of Object's names (to_s, inspect, hash) and for any other
# method the class defines.

class E
  def to_s = "e"
  def inspect = "i"
  def hash = 1
  def foo = 2
end
p E.new.respond_to?(:to_s)
p E.new.respond_to?(:inspect)
p E.new.respond_to?(:hash)
p E.new.respond_to?(:foo)
p E.method_defined?(:to_s)
p E.public_method_defined?(:hash)
p E.method_defined?(:foo)
class E
  undef_method :to_s
  remove_method :inspect
  undef :hash
  undef_method :foo
end
p E.new.respond_to?(:to_s)
p E.new.respond_to?(:inspect)
p E.new.respond_to?(:hash)
p E.new.respond_to?(:foo)
p E.method_defined?(:to_s)
p E.method_defined?(:inspect)
p E.method_defined?(:hash)
p E.method_defined?(:foo)

# a private method, undefined later
class A
  def bar = 1
  private :bar
end
p A.new.respond_to?(:bar)
p A.new.respond_to?(:bar, true)
p A.private_method_defined?(:bar)
class A; undef_method :bar; end
p A.new.respond_to?(:bar, true)
p A.private_method_defined?(:bar)

# a subclass instance, the undef in the superclass
class P1; def foo = 1; def to_s = "p"; end
class C1 < P1; end
p [C1.new.respond_to?(:foo), C1.new.respond_to?(:to_s), C1.method_defined?(:foo)]
class P1; undef_method :foo, :to_s; end
p [C1.new.respond_to?(:foo), C1.new.respond_to?(:to_s), C1.method_defined?(:foo)]

# the subclass undefs its own method, the superclass undefs another one
class P2; def foo = 1; def to_s = "p"; end
class C2 < P2; def foo = 2; end
p [C2.new.respond_to?(:foo), C2.new.respond_to?(:to_s)]
class C2; undef_method :foo; end
class P2; undef_method :to_s; end
p [C2.new.respond_to?(:foo), C2.new.respond_to?(:to_s), P2.new.respond_to?(:foo)]

# a module's method, undefined in the includer, then defined again
module M; def foo = 1; def to_s = "m"; end
class K; include M; end
p [K.new.respond_to?(:foo), K.new.respond_to?(:to_s), K.method_defined?(:to_s)]
class K; undef_method :foo, :to_s; end
p [K.new.respond_to?(:foo), K.new.respond_to?(:to_s)]
class K; def foo = 2; def to_s = "k"; end
p [K.new.respond_to?(:foo), K.new.respond_to?(:to_s), K.method_defined?(:to_s)]
puts K.new.to_s

# remove_method gives back Object's to_s; a later undef takes it away
class R; def foo = 1; def to_s = "r"; end
p [R.new.respond_to?(:to_s), R.public_method_defined?(:to_s)]
p [R.new.send(:foo), R.new.method(:foo).call]
class R; remove_method :to_s; end
p [R.new.respond_to?(:to_s), R.new.to_s.start_with?("#<R")]
class R; undef_method :to_s, :foo; end
p [R.new.respond_to?(:to_s), R.new.respond_to?(:foo)]
begin
  R.new.foo
rescue NoMethodError => e
  puts e.message
end

# in the class body
class B
  def foo = 1
  def to_s = "b"
  p [new.respond_to?(:foo), new.respond_to?(:to_s), method_defined?(:to_s)]
  undef_method :foo
  undef to_s
  p [new.respond_to?(:foo), new.respond_to?(:to_s), method_defined?(:to_s)]
end

# a query in a lambda or a block that runs after the undef
class Q; def foo = 1; def inspect = "q"; end
q = Q.new
pr = -> { q.respond_to?(:foo) }
pi = -> { q.respond_to?(:inspect) }
r = [1].map { q.respond_to?(:foo) }
class Q; undef_method :foo, :inspect; end
p [pr.call, pi.call, r, [1].map { q.respond_to?(:foo) }]

# objects of several classes in one Array
class X; def foo = 1; def to_s = "x"; end
class Y; def foo = 2; end
xs = [X.new, Y.new, 3]
p xs.map { |o| o.respond_to?(:foo) }
p xs.map { |o| o.respond_to?(:to_s) }
class X; undef_method :foo; end
p xs.map { |o| o.respond_to?(:foo) }

# an included module that defines and then undefs the name hides the
# superclass's method: the undef has run before the query
class SA; def puts = 1; def foo = 1; end
module SN; def puts = 2; undef_method :puts; def foo = 2; undef_method :foo; end
class SB < SA; include SN; end
p [SB.new.respond_to?(:puts, true), SB.new.respond_to?(:foo), SB.method_defined?(:foo)]

# a reopened Kernel undefs the name before the query: a later def and undef
# in the class do not give it back
module Kernel; undef_method :then; end
class SK; end
p [SK.method_defined?(:then), SK.public_method_defined?(:then)]
class SK
  def then = 1
  undef_method :then
end
