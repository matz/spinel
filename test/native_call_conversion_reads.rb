# spinel: gc-stress
# A native method's arguments are all evaluated before one of them is converted: a #to_str that assigns a variable does
# not change a later argument that reads it, alone or in an expression.
class Text
  def initialize(s, &b) = (@s, @b = s, b)

  def to_str
    @b.call
    @s
  end
end

def show(buffer, n) = p(n, buffer.get_string(0, 8))

at = [1, 4, 0, 2, 7, "none"] # (an element is converted where the call is made)

$length = 2
buffer = IO::Buffer.new(8)
show(buffer, buffer.set_string(Text.new("abcd") { $length = 0 }, at[0], $length + 0))

$length = 3
show(buffer, buffer.set_string(Text.new("efgh") { $length = 0 }, at[1], $length))

class Holder
  attr_accessor :length

  def initialize = @length = 2
  def write(buffer, at) = buffer.set_string(Text.new("ij") { self.length = 0 }, at, length)
  def twice(buffer, at) = buffer.set_string(Text.new("klmn") { @length = 0 }, at, @length * 2)
end
show(buffer, Holder.new.write(buffer, at[2]))
show(buffer, Holder.new.twice(buffer, at[3]))

size = 1
show(buffer, buffer.set_string(Text.new("op") { size = 0 }, at[4], size))
p size, $length
