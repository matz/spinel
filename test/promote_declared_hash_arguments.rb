# spinel: not-cruby -- stores into declared Integer Hashes check the machine word
class Stores
  # @rbs @a: Hash[Integer, Integer]
  # @rbs @b: Hash[Integer, Integer]

  def initialize
    @a = {0 => 0}
    @b = {0 => 0}
  end

  def value(h, v) = h[0] = v
  def key(h, v) = h[v] = 1

  def assigned(v)
    value(_x = @a, v)
  rescue TypeError
    :wide_value
  end

  def direct(h, v)
    h[v] = 1
    :stored
  rescue TypeError
    :wide_key
  end

  def splatted(v)
    args = [@b, v]
    key(*args)
  rescue TypeError
    :wide_key
  end

  def run
    p assigned(2)
    p direct(@b, 3)
    p splatted(4)
    p assigned(1 << 70)
    p direct(@b, 1 << 70)
    p splatted(1 << 70)
    p @a
    p @b
  end
end
Stores.new.run

# Reading a boxed value forces the declaration walk. Revisiting relay's
# parameter used to enqueue the self-assignment forever.
def store(h, v) = h[0] = [v, nil][0]
def relay(h, v)
  h = h
  store(h, v)
end
h = {0 => 0}
relay(h, 1 << 70)
p h
