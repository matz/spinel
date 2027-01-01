# An undef in a class stops the lookup of a name that Object, reopened, defines: an instance of the class or of one
# below it has no such method, whether the receiver's class is known or a list holds it.
def t = (yield rescue "#{$!.class}: #{$!.message}")
class Object
  def foo = 4
  def blk(a = 1) = yield(a)
  def kw(a:, b: 2) = [a, b]
  def rest(*a) = a
  def each_two; yield 1; yield 2; end
end
class C; undef foo, blk, kw, rest, each_two; end
class D < C; end
class E < D; def foo = 5; def blk = 9; end
class Q; end
objs = [C.new, D.new, E.new, Q.new]
objs.each do |o|
  p t { o.foo }
  p t { o.blk { |x| x + 1 } }
  p t { o.blk(3) { |x| x + 1 } }
  p t { o.kw(a: 1) }
  p t { o.rest(1, 2) }
  p t { a = []; o.each_two { |x| a << x }; a }
  p t { o.send(:foo) }
  p t { o.public_send(:rest, 1) }
  p t { o.respond_to?(:foo) }
  p t { o.method(:foo).call }
  p t { o&.foo }
end
p t { C.new.blk { |x| x } }
p t { C.new.kw(a: 1) }
p t { D.new.rest(1) }
p t { C.new.each_two { |x| p x } }
p t { [C.new].map(&:foo) }
p t { [Q.new].map(&:foo) }
p C.method_defined?(:foo), D.method_defined?(:foo), E.method_defined?(:foo), Q.method_defined?(:foo)
p C.instance_methods.include?(:foo), D.instance_methods.include?(:foo)
p defined?(C.new.foo), defined?(Q.new.foo)
p t { C.foo }, t { Q.foo }
p t { 1.foo }, t { "s".foo }, t { nil.foo }, t { [].foo }
