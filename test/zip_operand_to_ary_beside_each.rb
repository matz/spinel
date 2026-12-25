# zip asks to_ary once and then each, whatever each takes or yields, also where a typed to_ary answers nil.
class KA
  def to_ary = [9]
  def each = yield(7)
end
class KB
  def initialize = @a = [7]
  def to_ary = [9]
  def each(&b) = @a.each(&b)
end
class KC
  def to_ary = [9]
  def each(x = 1, &b)
    return enum_for(:each) unless b
    b.call(7)
  end
end
class KD
  def to_ary = [9]
  def each = 5
end
class KE
  def to_ary = [9]
  def each(n) = yield(n)
end
p [0].zip(KA.new)
p [0].zip(KB.new)
p [0].zip(KC.new)
p [0].zip(KD.new)
p [0].zip(KE.new)
class Un
  def initialize = @v = nil
  def set = (@v = [4]; self)
  def to_ary = (puts "ary"; @v)
  def each = (yield 7; yield 8)
end
p [0, 1].zip(Un.new.set)
p [0, 1].zip(Un.new)
p [0, 1].zip(Un.new, Un.new.set)
p [0, 1].zip([Un.new, 1][0])
