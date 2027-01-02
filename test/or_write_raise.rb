# `x ||= raise(...)` is `x || raise(...)`: a raise gives no value, so nothing is written.
def t
  p yield
rescue StandardError, UncaughtThrowError => e
  puts "#{e.class}: #{e.message}"
end

# a local, one first written there, a parameter
def first(v)
  x = v.index(1)
  x ||= raise("no 1")
  x + 1
end
def only
  begin
    x ||= raise("only")
  rescue RuntimeError
    p x
    x = 4
  end
  x
end
def need(a = nil, k: nil)
  a ||= raise(ArgumentError, "a")
  k ||= fail(ArgumentError, "k")
  [a, k]
end
t { first([2, 1]) }
t { first([2]) }
t { only }
t { need }
t { need(1) }
t { need(1, k: 2) }

# an @ivar, one with no other write, one a later call fills
class Conn
  def initialize(n) = (@n = n; @pool = nil)
  def n = (@n ||= raise("no n"))
  def missing = (@missing ||= raise("no missing"))
  def open(list) = @pool = list
  def pool = (@pool ||= raise("not connected"))
end
c = Conn.new(5)
t { c.n }
t { Conn.new(false).n }
t { c.missing }
t { c.instance_variables }
t { c.pool }
c.open([1, 2])
c.pool << 3
t { c.pool }

# an element: the receiver and the key run once, and nothing is stored
def say(x) = (puts "say #{x.inspect}"; x)
h = { 1 => 2 }
t { say(h)[say(1)] ||= raise("hit") }
t { say(h)[say(5)] ||= raise(KeyError, "miss") }
t { h }
d = Hash.new { |q, k| q[k] = k * 2 }
t { d[4] ||= raise("no") }
t { [7, nil][1] ||= raise(IndexError, "hole") }

# an attribute: the reader runs, the writer does not
class Box
  def v = (puts "read"; @v)
  def v=(x)
    puts "write"
    @v = x
  end
end
b = Box.new
t { b.v ||= raise("unset") }
b.v = 3
t { b.v ||= raise("unset") }
t { (ARGV.empty? ? nil : b)&.v ||= raise("none") }

# statements ahead of the raise, and throw
def why(x)
  x ||= (puts "why"; raise("no x"))
  x
end
t { why(1) }
t { why(nil) }
t { catch(:done) { (y = h[9]) ; y ||= throw(:done, :thrown); y } }

# under defined? nothing runs, and a raise of the program's own gives a value, which is written
class Own
  def raise(m) = "own #{m}"
  def go = (@v ||= raise("q"))
  def v = @v
  def asked = defined?(@w ||= raise("w"))
end
o = Own.new
t { o.go }
t { o.v }
t { o.asked }

# in a class body, the class's own @ivar
class Body
  @q = 1
  p(@q ||= raise("class body"))
end

# a local that the `||=` alone binds, which a lambda closes over
def kept
  begin
    x ||= raise("only")
  rescue RuntimeError
  end
  set = -> { x = 3 }
  get = -> { x }
  before = get.()
  set.()
  [before, get.(), x]
end
t { kept }

# defined? sees the assignment through parentheses
t { defined?((h[9] ||= raise("a"))) }
