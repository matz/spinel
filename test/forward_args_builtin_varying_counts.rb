# `def first(...) = @a.first(...)` whose callers pass different numbers of arguments hands each call's own on to the
# builtin: inside a block, after operands of its own, with a block or keywords, and by an alias or a Method.
require "stringio"
class Locked
  def initialize(a) = (@a = a; @m = Mutex.new)
  def first(...) = @m.synchronize { @a.first(...) }
  def index(...) = @m.synchronize { @a.index(...) }
  def sum(...) = @a.sum(...)
  alias total sum
  def push(...)
    @a.push(...)
    self
  end
  def last(...)
    x = @a.last(...)
    yield x if block_given?
    x
  end
  def max(...) = @a.max(...)
  def values_at(...) = @a.values_at(...)
  def inject(...) = @a.inject(...)
end
w = Locked.new([3, 4, 5])
p w.first, w.first(2), w.first(*[1]), w.first(*[])
p w.index(4), w.index { |x| x > 4 }
p w.sum, w.total { |x| x * 2 }, w.total(1)
p w.push(6).push(7, 8).last, w.last(2)
w.last(1) { |x| p x }
p w.max, w.max(2), w.max { |a, b| b <=> a }
p w.values_at(0), w.values_at(0, 1), w.inject(:+), w.inject(1, :+), w.inject { |a, b| a * b }
m = w.method(:first)
p m.call, m.call(2)
p((w.first(1, 2) rescue $!.message), (w.first("x") rescue $!.message))

class Store
  def initialize(h) = @h = h
  def fetch(k, ...) = @h.fetch(k.to_s, ...)
  def merge(...) = @h.merge(...)
end
s = Store.new({ "a" => 1 })
p s.fetch(:a), s.fetch(:b, 2), s.fetch(:c) { |k| k }, (s.fetch(:d) rescue $!.class)
p s.merge, s.merge({ "b" => 2 }), s.merge({ "a" => 3 }) { |_, x, y| x + y }

class Amount
  def initialize(v) = @v = v
  def round(...) = @v.round(...)
end
n = Amount.new(2.5)
p n.round, n.round(1), n.round(half: :even), n.round(0, half: :down)

class Text
  def initialize(s) = @s = s
  def split(...) = @s.split(...)
  def sub(...) = @s.sub(...)
end
t = Text.new("a b,c")
p t.split, t.split(","), t.split(",", 2), t.sub("a", "x"), t.sub("a") { "y" }

class Log
  def initialize(io) = @io = io
  def write(...) = @io.write(...)
  def puts(...) = @io.puts(...)
end
io = StringIO.new
l = Log.new(io)
l.write("a")
l.write("b", "c")
l.puts
l.puts("x", "y")
p io.string

# (one leading parameter destructured, and one with a default)
class Box
  def first((x, y), ...) = [1, 2, 3].first(...)
end
p Box.new.first([0, 0], 2)
class Inner
  def center(...) = "x".center(...)
end
class Outer
  def center(width = 3, ...) = Inner.new.center(width, ...)
end
p Outer.new.center
def total(a, ...) = a.sum(...)
p total([1, 2]), total([1, 2], 10)
