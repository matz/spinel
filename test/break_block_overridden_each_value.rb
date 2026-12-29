# A call with a `break` in its block answers what the method answered where
# no break is taken, not its receiver, also where a subclass overrides it.
class A
  def me = self
  def f(o)
    v = me.each { |x| break x if x == 9 }
    v
  end
  def g
    v = self.each { |x| break x if x == 9 }
    v
  end
end
class B < A
  def each
    yield 1
    :b
  end
end
class C < A
  def each
    yield 9
    :c
  end
end
p B.new.f(1), C.new.f(1), B.new.g, C.new.g
class D < A
  def each(a = 1)
    yield a
    "d"
  end
end
p D.new.f(1), D.new.g
class A2
  def each
    yield 1
    :a
  end
  def me = self
  def each_with_index
    yield 1, 2
    12
  end
  def f
    v = me.each { |x| break x if x == 9 }
    v
  end
  def g
    v = self.each { |x| break x if x == 9 }
    v
  end
  def h
    v = self.each_with_index { |x, i| break i if x == 9 }
    v
  end
end
class B2 < A2
  def each(k = 9)
    yield k
    yield 3
    :b
  end
  def each_with_index
    yield 9, 4
    "str"
  end
end
p A2.new.f, B2.new.f, A2.new.g, B2.new.g, A2.new.h, B2.new.h
class Bag
  def each = yield(1)
  def nx
    v = self.each do |x|
      next if x == 1
      break x
    end
    v
  end
end
class Sub < Bag
  def each = yield(3)
end
p Sub.new.nx, Bag.new.nx
