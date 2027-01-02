# spinel: share
# `super` in an exception class's own `==` compares as Exception#== does: the
# class, the message and the backtrace. Two that were never raised have none, so
# they are equal with the same message; one that was raised equals itself only,
# or one with the backtrace it has.

class Err < StandardError
  def ==(o) = super
end
class Under < Err
end
class Loud < ArgumentError
  attr_reader :n
  def initialize(n, text = "loud") = (@n = n; super(text))
  def ==(o)
    puts "Loud#== #{n} #{o.class}"
    super && n == o.n
  end
end
class Not < StandardError
  def ==(o) = !super
end
module Asks
  def ==(o) = super
end
class ByModule < KeyError
  include Asks
end
class OwnText < StandardError
  def message = "one text"
  def ==(o) = super(o)
end

def boom(k = Err, text = "a")
  raise k, text
rescue k => e
  e
end
def boom_any(k = Err, text = "a")
  raise k, text
rescue StandardError => e
  e
end

p Err.new("a") == Err.new("a"), Err.new("a") != Err.new("a")
p Err.new("a") == Err.new("b"), Err.new("a") != Err.new("b")
p Err.new("a") == Under.new("a"), Under.new("a") == Under.new("a")
p Err.new == Err.new, Err.new == Err.new("Err")
e = Err.new("a")
p e == e, e != e, e == nil, e != nil, e == "a", e == StandardError.new("a"), StandardError.new("a") == e
x = boom
y = boom
p x == y, x != y, x == x, x != x
x = boom_any
y = boom_any
p x == y, x != y, x == x, x != x
p x == Err.new("a"), Err.new("a") == x, x != Err.new("a")

[Err, Under, Not, ByModule, OwnText].each do |k|
  a = k.new("a")
  b = k.new("a")
  c = k.new("b")
  puts k
  p [a == b, a != b, a == c, a != c, a == a, a != a]
  p [a == nil, a == 1, a == "a", a == StandardError.new("a"), StandardError.new("a") == a, a == k]
  p [[a, 1] == [b, 1], [c, b].index(a), [a, b, c].count(a), { e: a } == { e: b }]
  p [(case a when b then :hit else :miss end), a === b, a === c]
  p [a.eql?(b), a.equal?(b), a.eql?(a)]
  [boom(k), boom_any(k)].each do |r|
    s = boom(k)
    t = boom_any(k)
    p [r == s, r != s, r == t, r != t, r == r, r != r]
    p [r == a, a == r, r != a, r == k.new("a"), k.new("a") == r]
  end
end

# The body runs, once, whatever super answers.
p Loud.new(1) == Loud.new(1), Loud.new(1) == Loud.new(2)
p Loud.new(1, "x") == Loud.new(1, "y"), Loud.new(1) != Loud.new(1)
p [Loud.new(1)].include?(Loud.new(1)), Loud.new(1) == 1

# A backtrace of its own given to one that was never raised counts.
a = Err.new("a")
b = Err.new("a")
a.set_backtrace(["f.rb:1"])
p a == b, b == a
b.set_backtrace(["f.rb:1"])
p a == b, b == a
b.set_backtrace(["f.rb:2"])
p a == b, a != b
