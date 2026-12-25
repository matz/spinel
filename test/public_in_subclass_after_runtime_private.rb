class A
  def self.hide(n) = private(n)
  def foo = 1
  hide :foo
end
class B < A
  public :foo
end
p B.new.foo
