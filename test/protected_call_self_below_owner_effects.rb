# A protected method a subclass defines, called from a method of the
# superclass: the arguments are evaluated once, a receiver class's
# method_missing takes the refused call, and `||=`, `&&=` and `+=` on a
# protected accessor test self as the plain call does.
$n = 0
def bump = ($n += 1; 2)

class Base
  def probe(o) = o.items(Array.new(bump, 0))
  def probe2(o) = o.pair(bump, [bump, bump].sum)
  def peek(o) = o.items([])
  def orw(o, v) = (o.slot ||= v)
  def andw(o, v) = (o.slot &&= v)
  def opw(o, v) = (o.count += v)
  def orw_stmt(o, v)
    o.slot ||= v
    :done
  end
  def orw_made(o) = (o.list ||= Array.new(bump, 7))
  def orw_m(o, v) = (o.made ||= v)
  def set(o, v) = (o.slot = v)
end

class Lazy < Base
  def show = [@slot, @count, @made]
  def initialize = @count = 0
  protected
  attr_accessor :slot, :count, :list
  def items(a) = a.size
  def pair(a, b) = [a, b]
  def made = @made
  def made=(v)
    @made = v
  end
end

class Deep < Lazy
  def method_missing(n, *a) = n == :items ? :mm : super
  def respond_to_missing?(n, p = false) = n == :items || super
end

def try
  p yield
rescue NoMethodError => e
  puts e.message
end

# each argument runs once, where the call runs and where it raises
try { Lazy.new.probe(Lazy.new) }
p $n
try { Base.new.probe(Lazy.new) }
p $n
try { Lazy.new.probe2(Lazy.new) }
p $n
try { Base.new.probe2(Lazy.new) }
p $n

# a receiver whose class has a method_missing
try { Base.new.peek(Deep.new) }
try { Base.new.peek(Lazy.new) }
try { Lazy.new.peek(Lazy.new) }

# ||=, &&= and += on a protected accessor
a = Lazy.new
try { Lazy.new.orw(a, 1) }
try { Lazy.new.orw(a, 5) }
try { Lazy.new.andw(a, 2) }
try { Lazy.new.opw(a, 3) }
try { Lazy.new.orw_stmt(a, 9) }
try { Lazy.new.orw_m(a, 4) }
try { Lazy.new.set(a, 6) }
p a.show
b = Lazy.new
try { Base.new.orw(b, 1) }
try { Base.new.andw(a, 8) }
try { Base.new.opw(b, 3) }
try { Base.new.orw_stmt(b, 9) }
try { Base.new.orw_m(b, 4) }
try { Base.new.set(b, 6) }
p a.show, b.show
$n = 0
c = Lazy.new
try { Lazy.new.orw_made(c) }
p $n
try { Base.new.orw_made(Lazy.new) }
p $n
