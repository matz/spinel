# A literal block on a call whose method never runs it is no part of the
# call, whichever method of the name answers: the builtin's, a class's own,
# or a declaration in a class body.
module Greets
  def hi = "hi"
end
class Host
  class << self
    include(Greets) { } if true
  end
  def a = :a
  def b = :b
  def self.pb(n) = public(n) { |x| x }
  def self.pv(*n) = private(*n) { |*| break 9 }
  def include(*names) = p(names)
  def go = include(String, Integer) { |*| break 9 }
  def put(n, v) = instance_variable_set("@#{n}", v) { |*| break 9 }
end
p Host.hi
ns = [:a, :b, "d"]
p Host.pb(ns[1]), Host.pv(:a)
Host.new.go
h = Host.new
h.put("d", 5)
p h.instance_variables
vals = [h, [10, 20]]
vals.each { |obj| p obj.instance_variable_defined?("@#{"d"}") { } }

# containers and the values they hold
q = Queue.new { |*| break 9 }
q.push("from-nil")
p q.pop(nil)
nat = Enumerator.new { |y| i = 0; loop { y << (i += 1) } }
p nat.slice_after { |x| x % 5 == 0 }.take(2) { |*| break 9 }
p 1.step(nil, 0.5).first(3) { }
v = [1, "a"][1]
p ["x"].unshift([1, "a"][0]) { }, [3.5].insert(0, v) { |*| break 9 }
e = [2.5, 3, nil][0]
p (1..e).to_s { }
s = +"ab"
s.instance_variable_set(:@tag, "orig")
p s.dup { }.clone(freeze: true).instance_variable_get(:@tag)
p Object.const_defined?(["Greets::Inner"].join) { |*| break 9 }
dd = Dir.new(".") { |b| b }
p dd.pos = 0
dd.close
c = ->(a) { a + 1 }.curry { |*| break 9 }
p((c << ->(x) { x * 10 }).call(4))

# a class's method that answers a missing name
class Slate
  def respond_to_missing?(sym, priv = false) = sym.to_s.start_with?("log_", "wrap_") || super
end
p Slate.new.respond_to?(:wrap_outer) { }

# constructors
class Stamp < Time
end
p Stamp.at(86400, 500000) { |*| break 9 }.usec
class Box
  def initialize(v) = @v = v
  def v = @v
end
x = [0..1, 2][0]
a = [1, 2, 3]
a[Box.new(x) { |*| break 9 }.v] = 9
p a

# a name only one class of the program answers beside the builtin
class Turn
  def rotate(*a) = [:turned, a]
end
def f(o, *a) = o.rotate(*a) { }
p f([3, 1, 2], 1), f(Turn.new)
class Interval < Range
end
p Interval.new(2, 4) { }.map { |i| i * 2 }
begin
  Time.new(*[1] * 8) { |*| break 9 }
rescue ArgumentError => e
  p e.message
end

# readers, and the capture of a method
strs = []
p strs.length { |b| b }
f = 1.5..3.5
p f.method(:max) { }.call, f.cover?([2..3, 1][0]) { |b| b }
