# spinel: int64
# spinel: not-cruby -- a declared Integer Hash checks both sides of a store
class Bounds
  # @rbs @h: Hash[Integer, Integer]

  def initialize
    @h = {0 => 0}
  end

  def wide_value(h, k)
    h[[k, nil][0]] = 1 << 70
  rescue TypeError
    :wide_value
  end

  def wide_key(h, v)
    h[1 << 70] = [v, nil][0]
  rescue TypeError
    :wide_key
  end

  def minimum(h)
    big = 2**65
    min = big - big - 9223372036854775807 - 1
    h[min] = min
  end

  def run
    p wide_value(@h, 1)
    p wide_key(@h, 2)
    minimum(@h)
    p @h
  end
end
Bounds.new.run
