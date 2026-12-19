# A concat or a push ending a block (or a branch that ends one) hands its
# receiver out as the block's value, and a method's returned Array likewise;
# an element of another class written through what the call answers lands
# in the receiver: the receiver stays boxed. It was the narrowed receiver
# under a boxed copy, and the write raised TypeError. (Apart from
# obj_array_tail_dropped: a write of another class through a boxed value
# keeps every Array of W boxed.)
class W
  def initialize(v)
    @v = v
  end
  attr_reader :v
end

class Z
  def v = 100
end

e1 = [W.new(1)]
[1].map { e1.concat([W.new(2)]) }[0] << Z.new
p e1.map(&:v)

e5 = [W.new(1)]
[1].map { e5.push(W.new(5)) }[0] << Z.new
p e5.map(&:v)

e6 = [W.new(1)]
r6 = [1].map { |x| e6.push(W.new(6)) if x > 0 }
r6[0] << Z.new
p e6.map(&:v)

e8 = [W.new(1)]
r8 = [2].each_with_object([]) { |x, acc| acc << e8.push(W.new(x)) }.then { |acc| acc }
r8[0] << Z.new
p e8.map(&:v)

def fresh = [W.new(7)]
m7 = [1].map { fresh }
m7[0] << Z.new
p m7[0].map(&:v)

# A reopened tap reads what its block answers
class Array
  def tap
    r = yield(self)
    r << Z.new if r.is_a?(Array)
    self
  end
end
e9 = [W.new(1)]
[1].tap { e9.push(W.new(9)) }
p e9.map(&:v)

# A program's `new` that answers a Thread reads its block's value
class Factory
  def new
    r = yield
    r << Z.new if r.is_a?(Array)
    Thread.current
  end
end
e10 = [W.new(1)]
Factory.new.new { e10.push(W.new(10)) }
p e10.map(&:v)
