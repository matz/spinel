# A String instance variable written in value position, `u = (@iv =
# clear)`, from a method that answers nil: the slot takes its nil, as the
# statement form does, where the String conversion raised TypeError.
def clear = nil
@iv = "x"
u = (@iv = clear)
p @iv, u
class W
  def initialize = @s = "a"
  def none = nil
  def put = (@s = none)
  def put2(x) = (@s = x.to_s)
  attr_reader :s
end
w = W.new
p w.put, w.s
p w.put2(5), w.s
def show(s) = p(s)
show("q")
