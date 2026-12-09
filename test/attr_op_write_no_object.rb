# `x.row += 1` and its kin, the value unused, on a receiver that is no object
# of the program's: CRuby's NoMethodError for the reader, where it runs
class Win
  attr_accessor :row
end

def two
  puts "never"
  2
end

def try
  yield
rescue NoMethodError => e
  puts e.message
end

def add(ws)
  ws.each { |w| w.row += two }
  puts "added"
end
add([])
try { add([1]) }
try { add(["a"]) }

x = 1
try { x.row += two; p x }
try { x.row ||= two; p x }
try { x.row &&= two; p x }
s = "a"
try { s.row -= two; p s }
try { s.row ||= two; p s }
try { s.row &&= two; p s }
a = [1]
try { a.row *= two; p a }
try { a.row ||= two; p a }
h = { a: 1 }
try { h.row <<= two; p h }
try { h.row &&= two; p h }
y = :y
try { y.row += two; p y }
try { y.row ||= two; p y }
f = 1.5
try { f.row += two; p f }
try { f.row &&= two; p f }
n = nil
try { n.row += two; p n }
try { n.row ||= two; p n }
try { n.row &&= two; p n }
try { p(n.row ||= two) }

# the receiver runs once, before the reader is looked for
def recv
  puts "recv"
  3
end
try { recv.row += two; p 0 }
try { recv.row ||= two; p 0 }

# an object's own store is as it was
def up(ws)
  ws.each { |w| w.row += 2 }
  ws.each { |w| w.row ||= 9 }
  ws.each { |w| w.row &&= w.row + 1 }
end
w = Win.new
w.row = 1
up([w])
p w.row
try { up([5]) }

# the each's own value read, over objects and over Integers
def each_up(ws) = ws.each { |x| x.row += 2 }
p each_up([w]).size, w.row
try { each_up([5]) }

# and over an object whose #each hands its block on
class Bx
  def initialize(w) = @w = w
  def each(&b) = [@w].each(&b)
end
p each_up(Bx.new(w)).size, w.row
