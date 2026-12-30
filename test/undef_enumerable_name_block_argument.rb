# A call of an Enumerable name undef_method took: a block argument that is no Proc is converted ahead of the lookup,
# after the arguments, and a variable of the class that holds nil raises nil's own error.
class Gone
  include Enumerable
  def each = (yield 1; yield 2; self)
  undef_method :each_with_index, :each_slice, :find
end

class Conv
  def to_proc = (p :conv; proc { |x| x })
end

def say(x) = (p x; x)
def given(n)
  p [n, yield]
rescue NoMethodError, TypeError, ZeroDivisionError => e
  p [n, e.class, e.message]
end

g = Gone.new
one = 1
given(:int) { g.each_with_index(&one) }
conv = Conv.new
given(:conv) { g.each_slice(say(2), &conv) }
none = nil
given(:none) { g.find(&none) }
given(:symbol) { g.find(&:odd?) }

def held(x, b) = x.find(&b)
[1, Conv.new, nil, proc { |v| v }].each { |b| given(:held) { held(Gone.new, b) } }

def anon(&) = Gone.new.find(&)
given(:anon) { anon { |v| v } }
given(:anon_none) { anon }

def on(x) = x.each_with_index { |v, i| p [v, i] }
def slices(x) = x.each_slice(say(3)) { }
given(:gone) { on(Gone.new) }
given(:nil) { on(nil) }
given(:gone) { slices(Gone.new) }
given(:nil) { slices(nil) }

# the block argument's expression runs once, after the arguments
zero = ARGV.length
given(:raises) { g.find(&((1 / zero); nil)) }
given(:runs) { g.find(&((1 / (zero + 1)); nil)) }
def made = (p :made; proc { |v| v })
given(:made) { g.find(&made) }
given(:order) { g.each_slice(say(2), &made) }
given(:method) { g.find(&method(:say)) }
