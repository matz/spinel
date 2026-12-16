# Range#size and #count of an Integer Range that is endless or beginless
# only at run time answer Infinity, as CRuby does: a boxed Range, a Range
# parameter, a method's answer, a literal whose end is computed, and an
# Enumerator whose size is Infinity

class Box
  def size = 42
  def count = 7
end

i = 0

# a boxed Range beside a closed one
t = [(1..Float::INFINITY), (1..3)][i]
p t.size
p t.count
u = [(1..3), (1..)][i + 1]
p u.size

# beside a program class owning size and count
a = [(1..Float::INFINITY), (1..3), Box.new][i]
p a.size, a.count
a = [(1..Float::INFINITY), (1..3), Box.new][i + 2]
p a.size, a.count

# beginless: count is Infinity, size raises
g = [(..5), (1..3)][i]
p g.count
begin
  p g.size
rescue TypeError => e
  p e.message
end

# a Range parameter and a method's answer
def sz(r) = r.size
def mk(n) = n > 0 ? (1..n) : (1..)
p sz(1..)
p sz(1..Float::INFINITY)
p sz(1..4)
p mk(i).size, mk(i).count, mk(3).size

# a literal whose end may be nil or an infinite Float at run time
p (1..(i > 0 ? 5 : nil)).size
p (1..(i + Float::INFINITY)).size
p (1..(i + 2.5)).size

# Float-ended and other ranges
[(1..2.5), (1...3.0), (1..-Float::INFINITY), (1.0..2.0), ("a".."c")].each do |r|
  p r.size
rescue TypeError => e
  p e.message
end

# an Enumerator whose size is Infinity
e = [loop, [1, 2].each][i]
p e.size
f = [[3].cycle, (1..4).each_slice(2)][i]
p f.size
f = [[3].cycle, (1..4).each_slice(2)][i + 1]
p f.size

# a closed Range's count still adds as an Integer
h = [(1..3), (1..5)][i]
p h.size + 1

# an endless instance of a Range subclass, typed and boxed
class Span < Range; end
s = Span.new(1, nil)
p s.size, s.count, Span.new(1, 5).size
x = [s, 3][i]
p x.size
