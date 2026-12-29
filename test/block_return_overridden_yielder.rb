# A `return` in a block leaves the method around the call also where a
# subclass overrides the method the block is given to, whether the call
# is on self or on another object.
class A
  def go = nil
  def run
    go { |x| return x }
    :none
  end
  def run2
    self.go { |x| return x }
    :none
  end
  def run3(o)
    o.go { |x| return x }
    :none
  end
end
class B < A
  def go = yield(3)
end
class C < A
  def go(&b) = b.call(4)
end
[A, B, C].each { |k| p k.new.run, k.new.run2, A.new.run3(k.new) }
a = A.new
p a.run3(a)
class A4
  def each = yield(1)
  def me = self
  def f1
    self.each { |x| [x].each { |y| return y + 1 } }
    :none
  end
  def f2
    self.each { |x| return x, 2 }
    :none
  end
  def f3
    begin
      me.each { |x| return x }
    ensure
      puts "ens"
    end
    :none
  end
  def f4
    self.each do |x|
      begin
        return x
      ensure
        puts "in"
      end
    end
    :none
  end
  def f5
    l = -> { self.each { |x| return x + 5 }; :l }
    [l.call, :after]
  end
  def f6
    self.each { |x| return }
    :none
  end
  def f7
    v = me.each { |x| break x + 7 }
    [v]
  end
  def f8
    self.each { |x| return "s#{x}" }
    "none"
  end
end
class B4 < A4
  def each = yield(3)
end
[A4.new, B4.new].each { |o| p o.f1, o.f2, o.f3, o.f4, o.f5, o.f6, o.f7, o.f8 }
class Bag
  def each = yield(1)
  def me = self
  def brk
    me.each do |x|
      return x if x
    end
    :none
  end
  def sum
    n = 0
    me.each { |x| n += x }
    n
  end
  def sum2
    n = 0
    self.each { |x| n += x }
    n
  end
end
class Sub < Bag
  def each = yield(3)
end
p Bag.new.brk, Sub.new.brk, Bag.new.sum, Sub.new.sum, Bag.new.sum2, Sub.new.sum2
