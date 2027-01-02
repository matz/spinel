# A class macro's loop that gives each round an empty Hash or Array of its own, which the methods made there keep.
class Calc
  def self.memoize(*names)
    names.each do |n|
      plain = instance_method(n)
      cache = {}
      define_method(n) { |*args| cache[args] ||= plain.bind_call(self, *args) }
    end
  end
  def slow(x) = (puts "slow #{x}"; x * 2)
  def text(x) = (puts "text #{x}"; "t#{x}")
  memoize :slow, :text
end
c = Calc.new
p c.slow(2), c.slow(2), c.slow(3), c.text(2), c.text(2), Calc.new.slow(2)

class Kept
  def self.memoize(*names)
    names.each do |n|
      cache = {}
      plain = instance_method(n)
      define_method(n) { |*args| cache.fetch(args) { cache[args] = plain.bind(self).call(*args) } }
      define_method("forget_#{n}") { cache.clear; self }
      define_method("#{n}_cache") { cache }
    end
  end
  def a(x) = [x]
  def b(x, y) = x + y
  memoize :a
  memoize :b
end
class KeptBelow < Kept
  def c = Object.new
  memoize :c
end
s = KeptBelow.new
p s.a(1).equal?(s.a(1)), s.b(1, 2), s.b("a", "b"), s.c.equal?(s.c), s.b_cache, s.a_cache
s.forget_b
p s.b_cache, Kept.new.a_cache, s.c_cache.size

class Log
  def self.field(*names)
    names.each do |n|
      seen = []
      define_method("add_#{n}") { |v| seen << v; self }
      define_method("all_#{n}") { seen }
    end
  end
  field :a, :b
end
l = Log.new
l.add_a(1).add_a("x").add_b(:y)
p l.all_a, l.all_b

class Maybe
  def self.memoize(*names)
    names.each do |n|
      cache = {}
      plain = instance_method(n)
      define_method(n) do |x|
        next cache[x] if cache.key?(x)
        cache[x] = plain.bind(self).call(x)
      end
    end
  end
  def slow(x) = x == 1 ? nil : x
  memoize :slow
end
c = Maybe.new
p c.slow(1), c.slow(1), c.slow(4)

# a macro of a module
module Memo
  def memoize(*names)
    names.each_with_index do |n, i|
      cache = {}
      m = instance_method(n)
      define_method(n) { |x = i| cache[x] ||= m.bind_call(self, x) }
    end
  end
end
class Left
  extend Memo
  def f(x) = x.to_s * 2
  def g(x) = x + 1
  memoize :f, :g
end
class Right
  extend Memo
  def f(x) = [x]
  memoize :f
end
p Left.new.f, Left.new.g, Left.new.f("q"), Right.new.f, Right.new.f.equal?(Right.new.f)
