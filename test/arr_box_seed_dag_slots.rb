# Exercises arr_box_other_form across locals, parameters, ivars, constants, and
# call DAGs for both a holding seed (only Array[Integer] or non-Array) and a
# dropped seed (another Array form hidden behind a boxed parameter/ivar).
SHARED = ARGV.size == 99 ? 42 : [1, 2]

class HeldHolder
  def initialize(v)
    @v = v
  end

  def read_v
    @v
  end

  def pass_param(x)
    y = x
    ARGV.size == 99 ? SHARED : y
  end
end

class DropHolder
  def initialize(v)
    @v = v
  end

  def read_v
    @v
  end
end

#: (HeldHolder h) -> Array[Integer]
def hold_seed(h)
  a = h.read_v
  b = h.pass_param(a)
  ARGV.size == 99 ? a : b
end

#: (DropHolder h) -> Array[Integer]
def drop_seed(h)
  h.read_v
end

h1 = HeldHolder.new(ARGV.size == 99 ? 0 : [3, 4])
p hold_seed(h1)

h2 = DropHolder.new(ARGV.size == 99 ? [1, 2] : [1.5, 2.5])
p drop_seed(h2)

ITEMS = ARGV.size == 99 ? 0 : [1, 2]

module ModDrop
  ITEMS = ARGV.size == 99 ? 0 : [1.5, 2.5]

  #: () -> Array[Integer]
  def self.read_items
    ITEMS
  end
end

p ModDrop.read_items

def relay_drop(prefix = 0, value)
  value
end

#: () -> Array[Integer]
def drop_relay
  relay_drop(ARGV.size == 99 ? [1, 2] : [1.5, 2.5])
end

def relay_hold(prefix = 0, value)
  value
end

#: () -> Array[Integer]
def hold_relay
  relay_hold(ARGV.size == 99 ? 0 : [1, 2])
end

p drop_relay
p hold_relay

class MasgnDropHolder
  def initialize(v)
    @v, _ = v, 0
  end

  def read_v
    @v
  end
end

class MasgnHoldHolder
  def initialize(v)
    @v, _ = v, 0
  end

  def read_v
    @v
  end
end

#: (MasgnDropHolder h) -> Array[Integer]
def drop_masgn_ivar(h)
  h.read_v
end

#: (MasgnHoldHolder h) -> Array[Integer]
def hold_masgn_ivar(h)
  h.read_v
end

#: () -> Array[Integer]
def drop_masgn_local
  x, _ = (ARGV.size == 99 ? [1, 2] : [1.5, 2.5]), 0
  x
end

p drop_masgn_ivar(MasgnDropHolder.new(ARGV.size == 99 ? [1, 2] : [1.5, 2.5]))
p hold_masgn_ivar(MasgnHoldHolder.new(ARGV.size == 99 ? 0 : [1, 2]))
p drop_masgn_local
