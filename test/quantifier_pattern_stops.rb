# all?, any?, none? and one? of a pattern ask pattern === element and stop
# once decided: $~ is left by that element, and a Hash's pairs are asked too
r = /k(\d)/
a = ["k1", "k3"]
x = a.any?(r)
p x, $1
x = ["z", "k3", "k4"].any?(r)
p x, $1
x = ["k5", "z"].all?(r)
p x, $~
x = ["k5", "k6"].all?(r)
p x, $1
x = ["k5", "z", "k7", "k8"].one?(r)
p x, $1
x = ["z", "k9"].none?(r)
p x, $1
x = [1, "k2", :k3].any?(r)
p x, $1
x = %w[a k4 b].index { |s| s =~ r }
p x, $1
x = [].any?(r)
p x, $1
class E
  include Enumerable
  def each = %w[k1 k2].each { |x| yield x }
end
x = E.new.any?(r)
p x, $1
x = E.new.all?(r)
p x, $1
def m(a, r) = [a.any?(r), $1]
p m(["k6"], r), $1
case "k8" when r then p $1 end
x = "k9 z".start_with?(r)
p x, $1
class Pt
  def initialize(&b) = @b = b
  def ===(x) = @b.call(x)
end
class Q
  def ===(x)
    p x
    true
  end
end
h = {a: 1, b: 2}
p h.all?(Q.new)
p [1, 2].all?(Q.new)
p [1, :a].any?(Q.new)
p h.any?(Q.new)
p({"x" => :y}.none?(Q.new))
p h.to_a.all?(Q.new)
class Cnt
  attr_reader :n
  def initialize(v) = (@v = v; @n = 0)
  def ===(x) = (@n += 1; x == @v)
end
def asks(coll, v)
  %i[any? all? none? one?].map do |m|
    c = Cnt.new(v)
    r = case m
        when :any? then coll.any?(c)
        when :all? then coll.all?(c)
        when :none? then coll.none?(c)
        else coll.one?(c)
        end
    [m, r, c.n]
  end
end
p asks([1, :a, 1, 2.5], 1)
p asks([:a, 1, nil], :a)
h = {a: 1, b: 2, c: 3}
c = Cnt.new([:a, 1])
p h.any?(c), c.n, h.all?(c), c.n, h.none?(c), c.n, h.one?(c), c.n
p h.all?(->(k) { k.is_a?(Array) }), h.any?(->(k) { k[1] > 2 }), h.one?(->(k) { k[1] > 1 })
p h.count([:b, 2]), h.count(Array), h.count(c)
e = {}
p e.any?(Array), e.all?(Array), e.none?(Array), e.one?(Array)
p [].any?(/a/), [].all?(/a/)
s = {"k" => "v"}
p s.any?(["k", "v"]), s.all?(["k", "w"]), s.none?(["z", "v"]), s.one?(Hash)
h = {a: 1, b: 2}
p h.all?(Pt.new { |x| Array === x })
p h.any?(Pt.new { |x| x == [:b, 2] })
p h.one?(Pt.new { |x| x == [:b, 2] })
p h.none?(Pt.new { |x| x == [:b, 2] })
p h.all?(Array), h.any?(Integer), h.none?(Array), h.one?(Array)
p h.all?([:a, 1]), h.any?([:a, 1]), h.one?([:a, 1])
p h.grep(Array), h.grep(Pt.new { |x| x[1] == 2 })
q = ->(x) { x.size == 2 }
p h.all?(q), h.any?(q), h.count([:a, 1])

# a pattern that changes the Hash it is asked over
class Pa
  def initialize(&b) = @b = b
  def ===(x) = @b.call(x)
end
def t
  p yield
rescue => e
  p [e.class, e.message]
end
def mk = {a: 1, b: 2, c: 3}
h = mk
t { h.any?(Pa.new { |x| h[:z] = 1; false }) }
h = mk
t { h.all?(Pa.new { |x| h[:z] = 1; true }) }
h = mk
t { h.none?(Pa.new { |x| h[:z] = 1; false }) }
h = mk
t { h.one?(Pa.new { |x| h[:z] = 1; false }) }
h = mk
n = 0
t { h.any?(Pa.new { |x| n += 1; h.clear; false }) }
p n
h = mk
n = 0
t { h.all?(Pa.new { |x| n += 1; h.clear; true }) }
p n
h = mk
n = 0
t { h.none?(Pa.new { |x| n += 1; h.delete(:b); h.delete(:c); false }) }
p n, h
h = mk
s = []
t { h.one?(Pa.new { |x| s << x; h.delete(:a); false }) }
p s, h
h = mk
t { h.any?(Pa.new { |x| h[:a] = 9; x[1] == 2 }) }
p h
h[:y] = 1
t { h.any?(Pa.new { |x| raise "boom" }) }
h[:w] = 1
p h.size
h = {a: 1, b: 2}
t { h.any?(Pa.new { |pair| h.clear; pair.nil? }) }
h = {a: 1, b: 2}
t { h.all?(Pa.new { |pair| h[:b] = 3; pair[1] < 3 }) }
h = {"a" => 1, "b" => 2}
t { h.all?(Pa.new { |pair| h["b"] = 3; pair[1] < 3 }) }
# (the same Hash behind a value known only at run time)
%w[any? all? none? one?].size.times do |i|
  x = [{a: 1, b: 2}, 1][0]
  pat = Pa.new { |pair| x[:q] = 1; i == 1 }
  t { i == 0 ? x.any?(pat) : i == 1 ? x.all?(pat) : i == 2 ? x.none?(pat) : x.one?(pat) }
  p x
  x[:later] = 1
  p x.size
end
x = [{a: 1, b: 2}, 1][0]
t { x.any?(Pa.new { |pair| raise "boom" }) }
x[:q] = 1
p x.size, x.any?(Pa.new { |pair| x.clear; false }), x
# (a pattern that deletes the entry it is asked)
x = [{1 => 2, 3 => 4, 5 => 6}, 1][0]
p x.any?(Pa.new { |pair| x.delete(pair[0]); pair == [3, 4] }), x
s = []
x = [{a: 1, b: 2, c: 3}, 1][0]
p x.none?(Pa.new { |pair| s << pair; x.delete(pair[0]); false }), s, x
x = [{"a" => 1, "b" => 2.5}, 1][0]
p x.all?(Pa.new { |pair| x.delete(pair[0]); true }), x
x = [{a: 1, b: 2, c: 3}, 1][0]
p x.one?(Pa.new { |pair| x.delete(:b); pair[1] > 1 }), x
p [[1, 2, 3], {a: 1}][0].any?(Pa.new { |v| v == 3 }), [[], {}][1].all?(Pa.new { |v| false })
