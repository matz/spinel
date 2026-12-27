# **nil in a parameter list: the method takes no keywords.
def a(x, y, **nil) = [x, y]
def b(**nil) = :b
def c(x, y = 1, **nil, &blk) = [x, y]
def d(x, **nil) = x

def t
  p yield
rescue ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

h = { foo: 1 }
none = {}
t { a(1, 2, foo: 1) }
t { a(1, foo: 1) }
t { a(1, 2, **h) }
t { a(1, 2, **none) }
t { a(1, h) }
t { a(1, 2, 3) }
t { b(foo: 1) }
t { b(**none) }
t { b(h) }
t { c(1, foo: 1) }
t { c(1, "a" => 1) }
t { d({ a: 1 }) }
t { d(a: 1) }
t { method(:a).call(1, 2, foo: 1) }
t { send(:a, 1, 2, foo: 1) }
t { proc { |x, **nil| x }.call(1, a: 2) }
t { proc { |x, **nil| x }.call(1, 2) }
t { lambda { |x, **nil| x }.call(1, a: 2) }

class K
  def initialize(**nil) = nil
  define_method(:dm) { |x, **nil| x }
  def method_missing(n, *a, **nil) = [n, a]
  def respond_to_missing?(*) = true
  def y = yield(1, a: 1)
end
t { K.new(a: 1) }
t { K.new.dm(1, a: 1) }
t { K.new.zork(1, a: 1) }
t { K.new.zork(1, 2) }
t { K.new.y { |x, **nil| x } }

class Sup; def m(*a, **k) = [a, k]; end
class Sub < Sup; def m(x, **nil) = super; end
t { Sub.new.m({ q: 1 }) }

p method(:a).arity, method(:b).arity, method(:c).arity, proc { |x, **nil| }.arity, lambda { |**nil| }.arity
p method(:a).parameters, method(:c).parameters

# a flagged Hash of a splat stays positional
def add(x, y = 1, **nil) = [x, y]
ruby2_keywords def pass(*a) = add(*a)
p pass(1, z: 2), add(*[1, Hash.ruby2_keywords_hash({ a: 1 })])
p ->(x, **nil) { x }.(*[Hash.ruby2_keywords_hash({ a: 1 })])
begin
  add(1, z: 2)
rescue ArgumentError => e
  p e.message
end

# a block argument with a flagged Hash of its own, and keywords after a flagged Hash
def add_with(x, y = 0, **nil, &b) = [x, y, b&.call]
def block_of(**k) = proc { k }
first = [1, Hash.ruby2_keywords_hash({ a: 1 })]
second = [Hash.ruby2_keywords_hash({ b: 2 })]
p add_with(*first, &block_of(*second)), add_with(*first, &block_of(c: 3)), add_with(*first)
begin
  add_with(1, a: 1, &block_of(*second))
rescue ArgumentError => e
  p e.message
end
class AddBase; def go(x, y = 0, **nil, &b) = [x, y, b&.call]; end
class AddSub < AddBase
  def go(first, second, &b) = super(*first, &block_of(*second))
  def block_of(**k) = proc { k }
end
p AddSub.new.go(first, second), Hash.ruby2_keywords_hash?(add_with(*first)[1])
