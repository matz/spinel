# A yielding method whose yield hands a method's answer, called on a subclass
# whose own method of the name answers nil.
class Base
  def v = 1
  def f = 1.5
  def s = "a"
  def y = :sym
  def a = [1, 2]
  def go = yield(v)
  def gof = yield(f)
  def gos = yield(s)
  def goy = yield(y)
  def goa = yield(a)
  def held
    x = v
    yield x
  end
  def two = yield(v, s)
  def stmt
    v
    yield 5
  end
  def kw = yield(k: v)
end
class Sub < Base
  def v = nil
  def f = nil
  def s = nil
  def y = nil
  def a = nil
end
class Loud < Base
  def v
    puts "loud"
    nil
  end
end
Sub.new.go { |k| p k }
Base.new.go { |k| p k }
Sub.new.gof { |k| p k }
Base.new.gof { |k| p k }
Sub.new.gos { |k| p k }
Base.new.gos { |k| p k }
Sub.new.goy { |k| p k }
Base.new.goy { |k| p k }
Sub.new.goa { |k| p k }
Base.new.goa { |k| p k }
Sub.new.held { |k| p k }
Base.new.held { |k| p k }
Sub.new.two { |k, l| p [k, l] }
Base.new.two { |k, l| p [k, l] }
Loud.new.stmt { |k| p k }
Loud.new.go { |k| p k.nil? }
Sub.new.kw { |k:| p k }
Base.new.kw { |k:| p k }
[Base.new, Sub.new, Loud.new].each { |o| o.go { |k| p k } }
