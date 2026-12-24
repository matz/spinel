HELD = String.new("held")
class Object; def tap = HELD; end
class R
  def initialize = (@b = String.new("abcdef"); @pos = 0)
  def take(n) = @b.byteslice(@pos, n).tap { @pos += n }
end
x = R.new.take(2)
x << "!"
p HELD, x
