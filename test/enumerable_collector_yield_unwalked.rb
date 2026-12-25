# a program that walks no Enumerable keeps the type of #each's yield
class Box
  include Enumerable
  def each
    p Array(yield(1))
    a = yield(2)
    p Array(a), a == nil, a&.succ, "#{a}"
    self
  end
end
Box.new.each { |v| v * 10 }
class Pair
  include Enumerable
  def each
    p Array(yield(1))
    yield 2
  end
end
Pair.new.each { p _1 }

# ...and with no Enumerable, a block that answers nil beside one that does not
class Plain
  def ints = p(Array(yield))
  def floats = p(Array(yield))
  def strs = p(Array(yield))
end
o = Plain.new
o.ints { 10 }
o.ints { nil }
o.floats { 1.5 }
o.floats { nil }
o.strs { "s" }
o.strs { nil }
