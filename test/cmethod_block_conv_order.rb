# A block argument's conversion (a false or non-callable value's TypeError, a
# program to_proc) runs after the receiver and the arguments, as in CRuby
require "tmpdir"

class Conv
  def initialize(tag) = @tag = tag
  def to_proc
    puts "to_proc #{@tag}"
    proc { |x| x }
  end
end

pat = File.join(Dir.tmpdir, "spinel_conv_order_none_*")
xs = [1, 2]
not_block = ARGV.size > 5 ? ->(x) {} : false
maybe_pr = ARGV.size > 5 ? false : proc { |x| x }

def try
  yield
rescue TypeError => e
  p e.message
end

# a class method: an acting argument, a keyword, a splat
try { Dir.glob((puts :arg; pat), &not_block) }
try { Dir.glob((puts :kw_pat; pat), base: (puts :kw; nil), &not_block) }
try { Dir.glob(*(puts :splat; [pat]), &not_block) }
try { File.open((puts :file; __FILE__), &not_block) }
try { IO.foreach((puts :io; __FILE__), &not_block) }
p Dir.glob((puts :arg; pat), &Conv.new(:glob))

# an Array iterator: an acting receiver, an argument, both
try { (puts :recv; xs).map(&not_block) }
try { xs.each_slice((puts :arg; 1), &not_block) }
try { (puts :recv; xs).each_slice((puts :arg; 1), &not_block) }
p (puts :recv; xs).map(&Conv.new(:map))
p (puts :recv; xs).each_slice((puts :arg; 1), &Conv.new(:slice)).to_a
p xs&.each_slice((puts :arg; 1), &Conv.new(:safe_nav))
# ...where a later argument writes what an earlier one read, the call gets
# the earlier read
fill_conv = Conv.new(:fill)
x = 1
p [0, 0, 0].fill(x, (x = 2; 1), &fill_conv)
x = 1
try { [0, 0, 0].fill(x, (x = 2; 1), &not_block) }
p x

# a method of the program's, and inside a method
def m(a, &b) = b.call(a)
p m((puts :arg; 1), &Conv.new(:m))
def in_method(xs, nb, c)
  begin
    (puts :recv; xs).map(&nb)
  rescue TypeError => e
    p e.message
  end
  (puts :recv; xs).each_slice((puts :arg; 1), &c).to_a
end
p in_method(xs, not_block, Conv.new(:in_method))

# two calls in one statement
p [(puts :one; xs).map(&Conv.new(:one)), (puts :two; xs).map(&Conv.new(:two))]

# the call making an iterated Enumerator stays the receiver: its yield shape
p (puts :recv; [4]).each_with_index.map(&maybe_pr)
# ...and its arguments run in their turn, ahead of the conversion, one or two
# calls down, from a builtin or a method of the program's
p (puts :recv; xs).cycle((puts :arg; 1)).map(&Conv.new(:cycle))
try { (puts :recv; xs).cycle((puts :arg; 1)).map(&not_block) }
p (puts :recv; xs).each_cons((puts :arg; 2)).map(&Conv.new(:cons))
try { xs.each_slice((puts :arg; 1)).map(&not_block) }
two_down = Conv.new(:two_down)
p (puts :recv; xs).each_slice((puts :arg; 1)).with_index((puts :arg2; 1)).map(&two_down)
try { (puts :recv; xs).each_slice((puts :arg; 1)).with_index((puts :arg2; 1)).map(&not_block) }
def slices(xs, k:) = xs.each_slice(k)
p slices((puts :recv; xs), k: (puts :kw; 1)).map(&Conv.new(:slices))
try { slices((puts :recv; xs), k: (puts :kw; 1)).map(&not_block) }

# a `&.` call: the arguments, then the conversion, and neither for nil
class Taker
  def take(a) = yield(a)
end
taker = ARGV.size > 5 ? nil : Taker.new
none = ARGV.size > 5 ? Taker.new : nil
p taker&.take((puts :arg; 1), &Conv.new(:safe_nav_m))
p (puts :recv; taker)&.take((puts :arg; 2), &Conv.new(:safe_nav_recv))
p none&.take((puts :never; 3), &Conv.new(:never))

# a `&.` call down the chain: its arguments run only past its own nil test;
# a boxed receiver's Enumerator keeps its yield shape
cycle_conv = Conv.new(:cycle_safe_nav)
[nil, [1, 2]].each do |x|
  p x&.cycle((puts :arg; 1)).then(&cycle_conv)
  p (x&.cycle((puts :arg2; 1))).then(&cycle_conv)
  p x&.each_with_index.map(&cycle_conv) if x
end

# a boxed receiver's call that is no Enumerator's maker runs in its turn,
# ahead of the conversion: an IndexError, a program's method_missing
class Ghost
  def method_missing(name, *args) = (puts "missing #{name}"; [7])
  def respond_to_missing?(*) = true
end
boxed = ARGV.size > 5 ? "ab" : [1, 2]
ghost = ARGV.size > 5 ? "s" : Ghost.new
begin
  p (puts :recv; boxed).fetch((puts :arg; 9)).then(&cycle_conv)
rescue IndexError => e
  p e.class
end
begin
  p (puts :recv; boxed).fetch((puts :arg; 9)).then(&not_block)
rescue IndexError, TypeError => e
  p e.class
end
p (puts :recv; ghost).send(:zork).map(&cycle_conv)
p ghost.zork((puts :arg; 1)).map(&cycle_conv)

# a method of the program's answering an Enumerator runs whole, ahead of the
# block argument, which it may rebind: called bare or on `self.`, one or two
# calls down, at the top level and inside a class
@pair = proc { |x, i| x * 10 + i.to_i }
def evens = [1, 2].each
p evens.map(&@pair)
p evens.each_with_index.map(&@pair)
p self.evens.each_with_index.map(&@pair)
class Rebinds
  def initialize = @f = proc { |x, i| x + i.to_i }
  def items = (@f = proc { |x, i| x * 10 + i.to_i }; [1, 2].each)
  def one = items.map(&@f)
  def one_self = self.items.map(&@f)
  def two = items.each_with_index.map(&@f)
  def two_self = self.items.each_with_index.map(&@f)
end
p Rebinds.new.one, Rebinds.new.one_self, Rebinds.new.two, Rebinds.new.two_self

# what an argument after the last one that acts reads is read ahead of a
# program to_proc, which may change it, and a splat another argument follows
# is expanded there; a last splat is read by the call
class Counts
  def initialize = (@count = 1; @xs = [1])
  def to_proc
    @count = 2
    @xs << 2
    proc { |i| i + 8 }
  end
  def take(*a) = a
  def kw(a, b:) = [a, b]
  def fill = [0, 0, 0].fill((puts :start; 0), @count, &self)
  def safe_fill(a) = a&.fill((puts :start; 0), @count, &self)
  def keyword = kw((puts :arg; 0), b: @count, &self)
  def splat_then_arg = take(*@xs, (puts :arg; 0), &self)
  def arg_then_splat = take((puts :arg; 0), *@xs, &self)
  # (a local naming the Array to_proc appends to)
  def alias_splat = (xs = @xs; take((puts :arg; 0), *xs, 5, &self))
  def joined_splats = (xs = @xs; take((puts :arg; 0), *xs, *xs, &self))
end
p Counts.new.fill, Counts.new.safe_fill([0, 0, 0]), Counts.new.safe_fill(nil)
p Counts.new.keyword, Counts.new.splat_then_arg, Counts.new.arg_then_splat
p Counts.new.alias_splat, Counts.new.joined_splats

# a splat expanded where it is evaluated runs a program's to_a in its turn:
# after the arguments ahead of it are read, before the conversion
class Spread
  def initialize(o) = @o = o
  def to_a = (@o.saw(:to_a); [[2]])
end
class Zips
  def initialize = (@xa = [1]; @seen = [])
  def saw(x) = @seen << x
  def to_proc = (@seen << :to_proc; @xa = [77]; proc { |t| @seen << t })
  def zip_in(b) = (s = Spread.new(self); [0].zip(@xa, *s, *b, &self); @seen)
  def safe_zip = (r = [0]; s = Spread.new(self); r&.zip(@xa, *s, [4], &self); @seen)
  def safe_nil = (r = nil; s = Spread.new(self); r&.zip(@xa, *s, [4], &self); @seen)
end
p Zips.new.zip_in([[3]]), Zips.new.safe_zip, Zips.new.safe_nil
