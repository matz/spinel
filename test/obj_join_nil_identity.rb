# A slot that sees two subclasses of one class, or nil: Object's identity
# questions answer for nil (frozen?, equal?, object_id), and in a family
# rooted at BasicObject the nil and class questions are nil's own.
class Coin
  def initialize(v) = @v = v
end
class Gold < Coin; end
class Silver < Coin; end
def mk(i) = i.even? ? Gold.new(i) : Silver.new(i)
def maybe(i) = i > 3 ? nil : mk(i)

x = maybe(5)
p [x.nil?, x.frozen?, x.equal?(nil), x.object_id == nil.object_id, x.class]
y = maybe(2)
p [y.nil?, y.frozen?, y.equal?(nil), y.is_a?(Coin), y.class]

class Bare < BasicObject
  def initialize(v) = @v = v
  def v = @v
end
class Left < Bare; end
class Right < Bare; end
def bare(i) = i.even? ? Left.new(i) : Right.new(i)
def maybe_bare(i) = i > 3 ? nil : bare(i)

z = maybe_bare(5)
p [z.nil?, z.class, z.frozen?, z.is_a?(NilClass)]
w = maybe_bare(1)
p w.v
begin
  w.nil?
rescue NoMethodError => e
  p e.message
end
