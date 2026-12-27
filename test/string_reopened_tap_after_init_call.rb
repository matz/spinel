# A call of tap (or then) on a String made in a def that runs before the
# program's later String#tap is defined answers with Object's own.
class Holder
  def initialize = ((@s = +"shared").tap { })
  def s = @s
end
H = Holder.new
class String
  def tap
    H.s
  end
end
p "x".tap { }, H.s

class Other
  def initialize
    @v = [1, 2].then { |a| a.sum }
    @w = "w".then { |s| s * 2 }
  end
  def v = [@v, @w]
end
O = Other.new
class Array
  def then
    :array_then
  end
end
class String
  def then
    :string_then
  end
end
p O.v, [3].then { 0 }, "q".then { 0 }
