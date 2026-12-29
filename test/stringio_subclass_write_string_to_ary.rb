# puts writes a String as it is, also an instance of a String subclass
# with its own to_ary: rb_io_puts never asks a String for to_ary.
require "stringio"
class S < String; def to_ary = ["other"]; end
class Up < StringIO
  def write(*a) = super(*a)
end
io = Up.new
io.puts(S.new("original"))
p io.string
class W; def write(*a) = (STDOUT.write(*a); a.sum(&:size)); end
$stdout = W.new
puts S.new("kept")
puts ["x", S.new("y")]
$stdout = STDOUT
