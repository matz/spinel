# A super in a subclass's initialize_dup or initialize_clone that runs before
# the superclass defines its own, or after it is removed, reaches Kernel's,
# which calls initialize_copy.
class Late; end
class LateSub < Late
  def initialize_dup(o) = (super; puts "LateSub dup")
  def initialize_clone(o) = (super; puts "LateSub clone")
  def initialize_copy(o) = puts("LateSub copy")
end
late = LateSub.new
late.dup
late.clone
class Late
  def initialize_dup(o) = (puts "Late dup"; super)
end
late.dup
late.clone
class Late
  def initialize_clone(o) = (puts "Late clone"; super)
end
late.dup
late.clone

# removed
class Gone
  def initialize_dup(o) = (puts "Gone dup"; super)
end
class GoneSub < Gone
  def initialize_dup(o) = (super; puts "GoneSub dup")
  def initialize_copy(o) = puts("GoneSub copy")
end
def dup_gone = GoneSub.new.dup
dup_gone
class Gone
  remove_method :initialize_dup
end
dup_gone

# no initialize_copy at all; ivars a super sets
class Plain; end
class PlainSub < Plain
  attr_accessor :v
  def initialize_dup(o) = (super; @v += 1)
end
plain = PlainSub.new
plain.v = 1
p plain.dup.v
class Plain
  def initialize_dup(o) = (super; @v = o.v * 10)
end
p plain.dup.v, plain.v

# the receiver's own class picks the initialize_copy
class Top; end
class Mid < Top
  def initialize_dup(o) = (super; puts "Mid dup")
end
class LowA < Mid
  def initialize_copy(o) = puts("LowA copy")
end
class LowB < Mid; end
lows = [LowA.new, LowB.new, Mid.new]
lows.each(&:dup)
class Top
  def initialize_dup(o) = (puts "Top dup"; super)
end
lows.each(&:dup)

# freeze: is initialize_clone's own
class Kw; end
class KwSub < Kw
  def initialize_clone(o, freeze: nil) = (super; puts "KwSub clone #{freeze.inspect}")
  def initialize_copy(o) = puts("KwSub copy")
end
kw = KwSub.new
kw.clone
kw.clone(freeze: false)
class Kw
  def initialize_clone(o, freeze: nil) = (puts "Kw clone #{freeze.inspect}"; super)
end
kw.clone(freeze: false)

# Kernel's takes the original alone
class Count; end
class CountSub < Count
  def initialize_dup(o)
    super(o, 1)
  rescue ArgumentError => e
    puts e.message
  end
end
count = CountSub.new
count.dup
class Count
  def initialize_dup(o, x) = puts("Count dup #{x}")
end
count.dup

# keywords count as one more argument of Kernel's initialize_dup
class KwCount; end
class KwCountSub < KwCount
  def initialize_dup(o)
    super(o, x: 1)
  rescue ArgumentError => e
    puts e.message
  end
end
kw_count = KwCountSub.new
kw_count.dup
class KwCount
  def initialize_dup(o, x:) = puts("KwCount dup #{x}")
end
kw_count.dup

# defined?(super) finds Kernel's, and the super answers self
class Asks; end
class AsksSub < Asks
  attr_accessor :n
  def initialize_dup(o)
    p defined?(super)
    super.n = 4
  end
  def initialize_copy(o) = 5
end
asks = AsksSub.new
p asks.dup.n
class Asks
  def initialize_dup(o) = (super; self)
end
p asks.dup.n
