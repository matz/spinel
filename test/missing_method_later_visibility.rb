# with a method_missing, a call reaches the method until a private or protected word closes it, then the hook
class S
  attr_writer :acc
  def foo(a = 1) = [:foo, a]
  def bar(a, k: 2) = [:bar, a, k]
  def each = yield(1)
  def to_s = "S!"
  def method_missing(n, *a, **kw, &b) = [:mm, n, a, kw, b && b.call(9)]
  def respond_to_missing?(*) = true
end
class T < S
  def foo(a = 3) = [:tfoo, a, super(a)]
end
class U
  def foo(a = 1) = [:ufoo, a]
  def bar(a, k: 2) = [:ubar, a, k]
  def each = yield(2)
  attr_writer :acc
end
def m(v)
  p v.foo, v.foo(5), v.bar(1), v.bar(1, k: 3), v.each { |x| x + 1 }
  p v.public_send(:foo), v.send(:foo, 4), v&.foo
  p v.acc = 4
end
def all = [S.new, T.new, U.new].each { |x| m(x) }
def one(v) = p(v.foo, v.bar(2), v.to_s, "#{v}", v.each { |x| x })
all
one(S.new)
class S
  private :foo, :to_s, :each, :acc=
  protected :bar
end
all
one(S.new)
class S
  public :foo, :each
end
all
one(S.new)
class S
  def peek(o) = [o.bar(1), o.foo]
end
p S.new.peek(S.new), T.new.peek(T.new)

# the hook comes later than the word
class V
  def foo = 2
end
module Ans
  def method_missing(n, *a) = [:ans, n, a]
  def respond_to_missing?(*) = true
end
def late(v) = p((v.foo rescue $!.message))
late(V.new)
late(U.new)
class V
  private :foo
end
late(V.new)
class V
  include Ans
end
late(V.new)
late(U.new)
