# Kernel#print writes through $stdout's write, not a print of the object's own,
# and evaluates its arguments before it reads $stdout. Kernel#puts calls puts.
require 'stringio'
class Own
  def initialize = @l = []
  attr_reader :l
  def write(*a) = (@l << [:write, a]; a.size)
  def print(*a) = (@l << [:print, a]; nil)
  def puts(*a) = (@l << [:puts, a]; nil)
end
class Reader
  attr_reader :print, :got
  def initialize = (@print = 1; @got = [])
  def write(s) = (@got << s; 1)
end
def cap(io)
  old = $stdout
  $stdout = io
  yield
  io
ensure
  $stdout = old
end
p cap(Own.new) { print("a", "b") }.l
p cap(Own.new) { print("a") }.l
p cap(Own.new) { print(1, nil, :s, [2]) }.l
p cap(Own.new) { print(k: 1) }.l
p cap(Own.new) { print({}) }.l
p cap(Own.new) { puts("a", "b") }.l
p cap(Own.new) { Kernel.print("a", 2) }.l
p cap(Own.new) { $stdout.print("a", 2) }.l
p cap(Reader.new) { print("r", 1) }.got
p cap(StringIO.new) { print("s", 1) }.string
def kw(h) = print("x", **h)
p cap(Own.new) { kw({}) }.l
p cap(Own.new) { kw({a: 1}) }.l
def swap(io)
  $stdout = io
  "v"
end
first, second = StringIO.new, Own.new
cap(first) { print(swap(second)) }
p first.string, second.l
print "to ", "the ", "terminal\n"
$\ = "!\n"
p cap(Own.new) { print("a", "b") }.l
