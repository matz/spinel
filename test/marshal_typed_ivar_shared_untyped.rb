# A container held both by an ivar typed as an Array of one element kind
# and by an untyped ivar loads as one object, as in CRuby.
class Pair
  attr_accessor :a, :p
  def initialize(x)
    @a = [1, 2]
    @p = x ? @a : "s"
  end
end
p Marshal.load(Marshal.dump(Pair.new(false))).a
q = Marshal.load(Marshal.dump(Pair.new(true)))
p q.a, q.p, q.a.equal?(q.p)
q.p << 3
p q.a
