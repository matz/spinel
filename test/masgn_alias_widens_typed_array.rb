# A multiple assignment hands a Float Array to another ivar, `@other, y =
# @buf, 1`: the two names hold one Array, so a String pushed through the
# other widens it for both, as a plain `@other = @buf` does.
class F
  def initialize = @buf = [0.0]
  def foreign
    @other, y = @buf, 1
    @other << "str"
    y
  end
  def buf = @buf
end
f = F.new
p f.foreign
p f.buf
a = [1, 2]
b, c = a, :x
b << "s"
p a, c
