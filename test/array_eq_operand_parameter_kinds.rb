# rbs_inline: enabled

# Array#== gives the Array to the parameter of the operand's == that takes a
# single argument, and to one an RBS signature types as an Array.
class Post
  def to_ary = [1]
  def ==(unused = 0, other) = other.class == Array
end
class Opt
  def to_ary = [1]
  def ==(other, size = 1) = other.size == size
end
class Typed
  def to_ary = [1]
  #: (Array[untyped]) -> bool
  def ==(other) = other.size == 1
end
p [1] == Post.new, [1] != Post.new
p [1] == Opt.new, [1, 2] == Opt.new
p [1] == Typed.new, ["a", 2] == Typed.new, ["a"] == Typed.new
