# a later private, protected or public word reaches a call with a block from where the word runs
class A
  def m(a, k: 2, &b) = b.call(a + k)
  def y(a) = yield(a) + 1
  def it2 = block_given? ? yield : :none
  def self.c = yield(:c)
  def self.d(&b) = b.call(:d)
end
class B < A
  def y(a) = yield(a) + 100
end
def t = (yield rescue "#{$!.class} #{$!.message}")
def go(o, k)
  p t { o.m(1) { |x| x * 2 } }
  p t { o.m(1, k: 5) { |x| x * 2 } }
  p t { o.y(3) { |x| x * 2 } }
  p t { o.it2 { 9 } }
  p t { o.it2 }
  p t { k.c { |x| [x] } }
  p t { k.d { |x| [x] } }
  p t { A.c { |x| [x, 1] } }
  p t { A.d { |x| [x, 1] } }
  pr = ->(x) { x.to_s }
  p t { o.m(1, &pr) }
  p t { o.y(4, &:succ) }
end
go(A.new, A)
go(B.new, B)
class A
  private :m, :y, :it2
  private_class_method :c, :d
end
go(A.new, A)
go(B.new, B)
class A
  public :m
  protected :y
  public_class_method :c
end
go(A.new, A)
go(B.new, B)
class A
  def cmp(o) = o.y(1) { |x| x }
end
p A.new.cmp(A.new)
