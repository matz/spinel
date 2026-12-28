# An override whose parameter default calls super or yields.
class Object
  def twice(v = 1)
    yield v
    yield 2
    3
  end
end

def thrice(v = 1)
  yield v
  yield 2
  yield 3
  4
end

class Base
  def go = thrice { |x| break [x] }

  def named
    s = []
    r = twice(5) { |x| s << x }
    [s, r]
  end
end

class ReadSuper < Base
  def twice(value = super())
    yield value
    9
  end
end

class DroppedSuper < Base
  def twice(value = (super(); 5))
    yield value
    8
  end
end

class Yielder < Base
  def twice(value = yield(1))
    yield value
    7
  end

  def thrice(value = yield(1))
    yield value
    6
  end
end

[Base, ReadSuper, DroppedSuper, Yielder].each { |k| p k.new.go, k.new.named }
