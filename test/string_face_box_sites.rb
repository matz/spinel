# String boxing through the static String face: a String that goes into a
# boxed (poly) slot keeps its identity and its later mutations, and a nil
# unset slot boxes as nil.
class Holder
  attr_reader :name

  def initialize(s)
    @name = s
    @unset = nil
  end

  def label
    @name
  end

  def tag(x)
    x
  end

  def unset
    @unset
  end

  def deconstruct
    "not an array"
  end

  def to_s
    @name
  end
end

class Widget
  def initialize
    @title = +"w"
  end

  def title
    @title
  end

  def to_s
    "widget:#{@title}"
  end

  def inspect
    "#<W #{@title}>"
  end
end

Pt = Struct.new(:a, :b)
Dt = Data.define(:x, :y)

def poly(flag)
  flag ? 42 : +"str"
end

def pick(flag, s)
  flag ? s : nil
end

# method returns, boxed through a poly slot
s = +"abc"
h = Holder.new(s)
r = [h.label, 1].first
puts r
puts r.equal?(s)
s << "d"
puts h.label

# ivar read in a boxed slot, set and unset
puts [h.unset, h.name].inspect
puts h.unset.nil?

# params, elements
def echo(x) = x
w = +"param"
e = echo(w)
puts e.equal?(w)
arr = [+"e0", 7]
arr[0] << "!"
puts arr.inspect
puts arr[0].equal?(arr.first)

# poly dispatch returns
puts poly(true)
puts poly(false)
v = poly(false)
v << "?"
puts v

# nil and a String through one slot
puts pick(true, +"yes").inspect
puts pick(false, +"yes").inspect

# exception messages
begin
  raise ArgumentError, +"bad " + "arg"
rescue => ex
  puts ex.message
  puts ex.message.frozen?
end
begin
  {}.fetch("k")
rescue KeyError => ex
  puts ex.message
end
begin
  Integer("zz")
rescue ArgumentError => ex
  puts ex.message
end

# Range / Struct / Data to_s and inspect
puts (1..3).to_s
puts ("a".."c").inspect
puts Pt.new(1, +"x").to_s
puts Dt.new(x: 1, y: +"y").inspect
puts [Widget.new, 1].first.to_s
puts [Widget.new, 1].first.inspect

# deconstruct returning a String
begin
  case h
  in [a]
    puts "matched"
  end
rescue TypeError => ex
  puts ex.class
end

# a reopened builtin's super, Kernel text
class String
  def to_s
    super
  end
end
puts "plain".to_s.start_with?("#<String:0x")

# frozen literal identity through a boxed slot
lit = "same"
pair = [lit, 2]
puts pair[0].equal?(lit)
puts pair[0].frozen?

# many allocations around a boxed String (GC)
keep = []
200.times { |i| keep << [h.label + i.to_s, i] }
puts keep.last.inspect
puts keep.size
