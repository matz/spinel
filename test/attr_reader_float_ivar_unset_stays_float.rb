# An attr_reader's Float ivar that no initialize assigns, or that an
# initialize sets to nil, reads nil until its first Float write. It keeps a
# Float field, its nil in the field's nil byte, as an Integer one does; it no
# longer boxes the slot. One that only a helper of initialize writes, which
# may read it through the reader first, still reads nil there.

class NoInit                      # no initialize at all
  attr_reader :v
  def set(x) = (@v = x; self)
end

class Acc                         # an initialize that writes another ivar only
  attr_accessor :w
  def initialize(n) = (@n = n)
  def n = @n
end

class NilInit                     # an initialize that sets it to nil
  attr_accessor :t
  def initialize(x) = (@x = x; @t = nil)
  def refresh = (t != @x ? (@t = @x; true) : false)
end

class Setup                       # the initialize's helper reads it, then writes it
  attr_reader :s
  def initialize(x) = setup(x)
  def setup(x)
    p s
    @s = x * 1.5
  end
end

class Other                       # sets another object's ivar to nil from its initialize
  attr_reader :s
  def initialize(o)
    setup
    o.instance_eval { @s = nil }
  end
  def setup
    p s
    @s = 0.5
  end
end

class Base                        # the reader in the parent, the write in the child
  attr_reader :b
end
class Kid < Base
  def set(x) = (@b = x)
end

class Fill                        # ||= on the unset ivar, then nil again
  attr_reader :f
  def fill = (@f ||= 4.5)
  def clear = (@f = nil)
end

class Seven                       # the same reader name, an Integer
  attr_reader :v
  def initialize = (@v = 7)
end

def show(x) = (x.nil? ? "nil" : (x * 2).to_s)

a = NoInit.new
p a.v, a.v.nil?
begin
  p a.v + 1.0
rescue NoMethodError => e
  puts e.class
end
xs = [a, Seven.new]
xs.each { |o| p o.v }
a.set(ARGV.length + 1.5)
p a.v * 2.0
xs.each { |o| p o.v }
ns = [NoInit.new, NoInit.new.set(2.5), NoInit.new.set(ARGV.length + 0.25)]
p ns.map(&:v), ns.map(&:v).compact.sum
d = NoInit.new
e = d.dup
d.set(3.0)
p d.v, e.v

g = Acc.new(3)
p g.w, (g.w || -1.0)
g.w = g.n * 0.5
p g.w
g.w = nil
p g.w.nil?

h = NilInit.new(ARGV.length + 0.5)
p h.t, h.refresh, h.t, h.refresh
h.t = nil
p h.t.nil?, h.refresh, h.t

p Setup.new(ARGV.length + 2).s
st = Setup.new(1)
p Other.new(st).s, st.s

k = Kid.new
p k.b
k.set(ARGV.length + 3.5)
p k.b, Base.new.b

f = Fill.new
puts show(f.f)
f.fill
puts show(f.f)
f.clear
puts show(f.f)
f.fill
p f.f
