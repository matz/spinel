# to_io on a value that may be an IO or a StringIO the program gave a to_io of its
# own: the join is boxed, and each arm answers its class. The call was typed by
# the IO arm alone, and the C assigned the StringIO to an IO slot.
require "stringio"
class StringIO
  def to_io = self
end
[0, 1].each do |i|
  x = [STDOUT, StringIO.new][i]
  p x.to_io.class
end
