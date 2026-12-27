# super from a Struct's own size and length is the count of its members.
S = Struct.new(:x, :y)
class S
  def size = super + 10
  def length = super() + 20
end
p S.new(1, 2).size, S.new(1, 2).length
