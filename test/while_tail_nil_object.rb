# A method that returns an object early and otherwise ends in a while or until
# answers nil there: the caller sees nil, never a zeroed or unchecked object.

# A small class with readers only: a by-value candidate.
class Hit
  attr_reader :pos
  def initialize(pos); @pos = pos; end
end

def scan(s, ch)
  i = 0
  while i < s.size
    return Hit.new(i) if s[i] == ch
    i += 1
  end
end

h = scan("hello", "z")
puts(h ? "found at #{h.pos}" : "not found")
h2 = scan("hello", "l")
puts "found at #{h2.pos}" if h2

# Compared with nil, and its nil? asked.
class Mark
  attr_reader :x
  def initialize(x); @x = x; end
end

def mark(n)
  return Mark.new(n) if n > 1
  until true; end
end

m = mark(0)
p(m ? m.x : :none)
p mark(0).nil?
p mark(0) == nil
p mark(2).x

# A heap class (a writer): a call on the nil raises NoMethodError.
class Cell
  attr_accessor :v
  def initialize(v); @v = v; end
end

def cell(n)
  return Cell.new(n) if n > 1
  while false; end
end

begin
  p cell(0).v
rescue NoMethodError => e
  puts e.message
end
q = cell(5)
q.v = 9
p q.v

# A String, an Array and a Hash returned early.
def str(n)
  return "s" * n if n > 1
  while false; end
end

def arr(n)
  return [n] if n > 1
  while false; end
end

def hsh(n)
  return { n => n } if n > 1
  while false; end
end

def tryit
  yield
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
end

tryit { p str(0).upcase }
tryit { p str(0).size }
tryit { p arr(0).size }
tryit { p arr(0).first }
tryit { p hsh(0).size }
tryit { p hsh(0)[1] }
p str(3), arr(3), hsh(3)

# A module's method, through an including class.
class Pin
  attr_reader :x
  def initialize(x); @x = x; end
end

module Finder
  def find_pin(a)
    i = 0
    while i < a.size
      return a[i] if a[i].x > 1
      i += 1
    end
  end
end

class Shelf; include Finder; end

f = Shelf.new.find_pin([Pin.new(0)])
p f.nil?
p(f ? f.x : :none)
p Shelf.new.find_pin([Pin.new(5)]).x
begin
  Shelf.new.find_pin([Pin.new(1)]).x
rescue NoMethodError => e
  puts e.message
end
