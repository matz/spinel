# A concat whose value is thrown away joins its operands' elements to the
# receiver's, as a parameter takes its argument: a method's returned Array
# of one class, a literal of objects or another such local leaves the
# receiver the typed Array of that class. Only a literal of rows or a
# local's read used to, and `ca.concat(made(3))` or `cl.concat([W.new(1)])`
# boxed the receiver and every Array it reached (total's parameter, made's
# result). An operand holding another class keeps the receiver boxed.
class W
  def initialize(v)
    @v = v
  end
  attr_reader :v
end

class Z
  def v = 100
end

def made(n)
  out = []
  n.times { |i| out << W.new(i) }
  out
end

def mixed = [W.new(1), Z.new]

def total(a)
  s = 0
  a.each { |w| s += w.v }
  s
end

ca = [W.new(10)]
ca.concat(made(3))
p total(ca)

cl = [W.new(10)]
cl.concat([W.new(1)], made(2), cl)
p total(cl), cl.size

cm = [W.new(10)]
cm.concat(mixed)
p cm.sum(&:v)

# Where the concat's value is read (a local, a method's value, a block's or
# an if's), those operands keep the receiver boxed: the value can leave
# where no slot sees it. Narrowed, it was the receiver under a boxed or
# untyped slot: the C did not compile, or the value read as an empty Array
# or nil. (Each uses its own operands: a boxed made would box every
# receiver above.)
class Bag
  def initialize
    @items = [W.new(1)]
  end

  def add_all = @items.concat([W.new(2)])
  def items = @items
end

bag = Bag.new
p bag.add_all.size, bag.items.map(&:v)

def grow(a) = a.concat([W.new(6)])
p grow([W.new(5)]).map(&:v)

cv = [W.new(1)]
r = cv.concat([W.new(2)])
p r.map(&:v), r.equal?(cv)
cb = [W.new(1)]
p [1].map { cb.concat([W.new(2)]) }[0].map(&:v)
ci = [W.new(1)]
p (ci.concat([W.new(2)]) if ci.size > 0).map(&:v)

# An empty [] operand adds nothing, for a table of rows too.
ce = [W.new(1)]
ce.concat([])
ce.concat([], [W.new(2)])
p ce.map(&:v)
rows = [[1, 2]]
rows.concat([])
p rows

# A call that may reach two overrides answers a boxed Array: the receiver
# stays boxed. Narrowed by one override's result, the concat was refused.
class Shelf
  def items = [W.new(7)]
end

class TallShelf < Shelf
  def items = [W.new(8)]
end

class Stock
  def initialize
    @l = [W.new(1)]
  end

  def take(shelf)
    @l.concat(shelf.items)
    nil
  end

  def size = @l.size
end

st = Stock.new
st.take(Shelf.new)
st.take(TallShelf.new)
p st.size
ov = [W.new(1)]
ov.concat((ARGV.empty? ? TallShelf.new : Shelf.new).items)
p ov.map(&:v)

# A method's last statement is the method's value, even where no caller
# reads it: such a concat keeps the receiver boxed. Narrowed, the method
# returned the typed Array from its boxed C result, which did not compile.
# (Its own helpers: a denied made(1) or total(@out) would box every
# receiver above.)
class Holder
  def initialize
    @out = [W.new(1)]
  end

  def fill
    @out.concat([W.new(4)])
  end

  def fill_made
    @out.concat(spare)
  end

  def spare = [W.new(0)]

  def out = @out
end

hd = Holder.new
hd.fill
hd.fill_made
p hd.out.sum(&:v)

# An Array.new whose block may break with another Array answers that Array,
# which no slot sees: the receiver stays boxed. Narrowed, the concat was
# refused.
bk = [W.new(1)]
bk.concat(Array.new(2) { |i| break [Z.new] if ARGV.empty?; W.new(i) })
p bk.map(&:v)
