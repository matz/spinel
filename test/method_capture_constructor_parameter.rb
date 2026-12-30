class Money
  attr_reader :value
  def initialize(v) = @value = v
end

class Pair
  attr_reader :value
  def initialize(v, k: 1) = @value = v * k
end

class Plain; end

def ctor(k) = k.method(:new)
p ctor(Money).call(3).value
p ctor(Pair).call(3, k: 5).value
p [1, 2].map(&ctor(Money)).map(&:value)
p ctor(Plain).call.class
