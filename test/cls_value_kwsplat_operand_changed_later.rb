# A `**` operand of a class method called on a Class value spreads the
# pairs it holds where it stands, as CRuby does: a later keyword value that
# changes the Hash changes no pair the call takes from it.
module A
  def self.g(a = 0, **kw) = [a, kw]
end
module C
  def self.g(a = 1, **kw) = [:c, a, kw]
end

# a typed Hash
def go(m, h) = m.g(7, **h, z: h.clear)
p go(A, { x: 1 })
p go(C, { x: 1 })
def gm(m, h) = m.g(7, **h.merge!(y: 2), z: h.delete(:y))
p gm(A, { x: 1 })

# a Hash with String keys, and one of several keys
def gs(m, h) = m.g(1, **h, z: h.clear)
p gs(A, { "s" => 1 })
def gi(m, h) = m.g(0, **h, w: h.clear)
p gi(C, { a: 1, b: 2 })

# a boxed operand: a Hash or nil, an object converted by its to_hash (once),
# a value that has none, a Hash subclass (no initialize_copy runs)
x = ARGV.empty? ? { k: 1 } : nil
def gn(m, h) = m.g(**h, z: h&.clear)
p gn(A, x)
y = ARGV.empty? ? nil : { k: 1 }
p gn(A, y)
class Conv
  def initialize = @n = 0
  def to_hash = (@n += 1; { c: @n })
end
def gc(m, o) = m.g(1, **o, z: o.to_hash)
p gc(A, ARGV.empty? ? Conv.new : {})
begin
  p gc(A, ARGV.empty? ? 5 : {})
rescue TypeError => e
  puts "TypeError: #{e.message}"
end
class SubH < Hash
  def initialize_copy(o) = (puts "copy!"; super)
end
s = SubH.new
s[:q] = 1
def gsub(m, h) = m.g(**h, w: h.delete(:q))
p gsub(C, ARGV.empty? ? s : nil)

# a later boxed `**` whose to_hash changes the Hash
class Clr
  def initialize(h) = @h = h
  def to_hash = (@h.clear; { c: 1 })
end
def gt(m, h, o) = m.g(**h, **o)
h = { x: 1 }
p gt(A, h, ARGV.empty? ? Clr.new(h) : {})
