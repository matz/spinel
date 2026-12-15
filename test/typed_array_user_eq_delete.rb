# Array#delete of a user object whose class defines == from a typed Array:
# every element `element == object` holds for is removed and the last one
# answered, as CRuby's rb_equal asks it. These used to be refused at
# compile time.
class Coin
  attr_reader :v
  def initialize(v) = @v = v
  def ==(o) = o == @v
end

class Pat
  def ===(o) = o > 1
end

b = [0, 1, 0]
p b.delete(Coin.new(0)), b
p b.delete(Coin.new(5)), b
c = [0, 1, 0]
p c.delete(Coin.new(5)) { :none }, c.delete(Coin.new(1)) { :none }, c

f = [1.0, 2.0, 1.0]
p f.delete(Coin.new(1.0)), f
p f.delete(Coin.new(3.0)) { :gone }

# a class with only === deletes nothing
d = [1, 2, 3]
p d.delete(Pat.new), d

# a frozen array raises only once an element matches
fr = [0, 1, 0].freeze
p fr.delete(Coin.new(5))
begin
  fr.delete(Coin.new(0))
rescue => e
  p e.class
end

# the block's parameter is the object itself, made once
$n = 0
def mk = ($n += 1; Coin.new(0))
g = [0, 1, 0]
p g.delete(mk) { |x| x.v }, $n, g

# String#== asks an object without #to_str nothing: not there
s = ["a"]
p s.delete(Coin.new("a")), s

# a boxed value that holds such an object at run time
x = [Coin.new(1), 1][ARGV.size]
xi = [0, 1]
p xi.delete(x), xi
y = [Coin.new(1.0), 1.0][ARGV.size]
yf = [1.0, 2.0]
p yf.delete(y), yf

# each element is read as the == calls before it left the array
class Grow
  def initialize(a) = @a = a
  def ==(o) = (@a << 9 if @a.size < 6; o == 1)
end
gr = [1, 2, 1]
p gr.delete(Grow.new(gr)), gr

# an == that raises leaves what it has already compared
class Boom
  def ==(o) = (raise "boom" if o == 2; false)
end
bm = [1, 2, 3]
begin
  bm.delete(Boom.new)
rescue => e
  p e.message
end
p bm

# an == that empties the array: the cut only ever shortens it
class Clr
  def initialize(a) = @a = a
  def ==(o) = (@a.clear if o == 3; o == 1)
end
cl = [1, 2, 3, 4, 5]
p cl.delete(Clr.new(cl)), cl

# a boxed whole Float is == the Integer element
z = [2.0, 1][ARGV.size]
zi = [1, 2, 1]
p zi.delete(z), zi
