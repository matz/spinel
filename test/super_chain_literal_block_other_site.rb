class A
  def f = yield("abc")
end
class B < A
  def f(c) = super()
end
class C < B
  def f(c) = super(c) { |s| s.upcase }
end
p C.new.f(1)
p B.new.f(1) { |s| s.size }
