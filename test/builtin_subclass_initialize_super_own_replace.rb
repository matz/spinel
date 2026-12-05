# A bare super in the initialize of a String, Array or Hash subclass sets
# the value with the builtin's replace or clear, not the subclass's own,
# as CRuby's initialize does: a replace that wraps its argument wraps
# only the calls the program makes.
class Buf < String
  def initialize(str = "")
    super
  end
  def replace(value) = super("[#{value}]")
  def clear = super.tap { @cleared = true }
end
p Buf.new("a"), Buf.new, Buf.new("b").replace("c")
class L < Array
  def initialize(*a) = super
  def replace(v) = super(v.map { |x| x * 10 })
  def clear = (@c = 1; super)
end
p L.new([1, 2]), L.new, L.new([1]).replace([3])
class H < Hash
  def initialize(*a) = super
  def replace(v) = super({ wrapped: v })
end
h = H.new(5)
p h[:x], H.new.size
