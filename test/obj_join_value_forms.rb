# Values of two subclasses joined at their base class, reaching a slot or
# an answer through forms the earlier join tests leave out. Each case has
# its own classes, so no case widens another's slots.

# a kept left operand boxed for `||`: the object's own class answers
class KBase
  def tag = "base"
end
class KA < KBase
  def tag = "ka"
end
class KB < KBase
  def tag = "kb"
end
def kpick(f) = f ? KA.new : KB.new
p((kpick(true) || 7).tag)
p((kpick(false) || "s").tag)

# a hand-written writer's `||=` and `&&=`: the value read back is the reader's class
class WBase; end
class WA < WBase; end
class WB < WBase; end
class WHolder
  def value = @value
  def value=(v)
    @value = v
  end
end
wh = WHolder.new
wh.value ||= WA.new
p wh.value.class
wh.value &&= WB.new
p wh.value.class
wv = (wh.value &&= WA.new)
p wv.class

# a pattern binding an object of one subclass into a local of the base
class PBase; end
class PA < PBase; end
class PB < PBase; end
px = PB.new
case PA.new
in px
  puts "bound #{px.class}"
end
py = PB.new
case [PA.new, 1]
in [py, Integer]
  puts "in array #{py.class}"
end
pz = PB.new
PA.new => pz
puts "rightward #{pz.class}"

# a method's last write of one subclass, its other return another
class TBase; end
class TA < TBase; end
class TB < TBase; end
def tpick(flag)
  return TB.new if flag
  x = TA.new
end
p tpick(false).class
p tpick(true).class
def tpick2(flag)
  if flag
    TB.new
  else
    y = TA.new
  end
end
p tpick2(false).class

# a hand-written reader's own answer kept by `||=`, the writer's value the
# other subclass
class RBase; end
class RA < RBase; end
class RB < RBase; end
class RHolder
  def value = RA.new
  def value=(v)
    @v = v
  end
end
rh = RHolder.new
rx = (rh.value ||= RB.new)
p rx.class

# a class variable's `||=` and `&&=` as values, one subclass each
class CBase; end
class CA < CBase; end
class CB < CBase; end
class CHolder
  @@c = nil
  def self.get = (@@c ||= CA.new)
  def self.set = (@@c &&= CB.new)
end
p CHolder.get.class
p CHolder.set.class

# a scalar multiple assignment (`x, = a`) into a local typed as the base
class XBase
  def tag = "xbase"
end
class XA < XBase
  def tag = "xa"
end
class XB < XBase; end
def scalar_masgn
  x = XB.new
  a = XA.new
  x, = a
  x.tag
end
p scalar_masgn

# ...into an @ivar typed as the base (`@x, = a`)
class IBase
  def tag = "ibase"
end
class IA < IBase
  def tag = "ia"
end
class IB < IBase
  def tag = "ib"
end
def imk(i) = i.even? ? IA.new : IB.new
class IHolder
  def initialize(i) = @x = imk(i)
  def put
    a = IA.new
    @x, = a
    @x.tag
  end
end
p IHolder.new(1).put

# ...into a local after a splat (`*r, x = a`)
class QBase
  def tag = "qbase"
end
class QA < QBase
  def tag = "qa"
end
class QB < QBase
  def tag = "qb"
end
def qmk(i) = i.even? ? QA.new : QB.new
def post_splat(i)
  x = qmk(i)
  a = QA.new
  *r, x = a
  [x.tag, r.size]
end
p post_splat(1)
