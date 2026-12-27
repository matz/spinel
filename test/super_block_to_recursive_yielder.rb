# super passing its block on to a method that yields and calls itself, in a program that makes no object of the superclass's
class B
  def again(n)
    v = yield
    again(n - 1) { yield } if n > 0
    v
  end
  def opt(n, k: 1)
    yield n * k
    opt(n - 1, k: k + 1) { |x| yield x } if n > 0
    self
  end
  def each_down(n, &b)
    b.call(n)
    each_down(n - 1, &b) if n > 0
  end
end
class C < B
  def again(n, &b) = super(n, &b)
  def opt(n, k: 1, &b) = super(n, k: k, &b)
  def each_down(n, &b) = super(n, &b)
end
class Cz < B
  def again(n, &b) = super
end
class Dd < C
  def again(n, &b) = super(n, &b)
end
module M
  def again(n, &b) = super(n, &b)
end
class Em < B
  include M
end
class Pm < B
  prepend M
end
p C.new.again(2) { 5 }
l = []
p C.new.opt(2) { |x| l << x }.class
C.new.each_down(2) { |x| l << x }
p l
p Cz.new.again(1) { :z }
p Dd.new.again(1) { "dd" }
p Em.new.again(1) { 1.5 }
p Pm.new.again(1) { nil }
c = 0
C.new.again(3) { c += 1 }
p c
pr = proc { :pr }
p C.new.again(1, &pr)
begin
  C.new.again(0)
rescue LocalJumpError => e
  p e.class
end
