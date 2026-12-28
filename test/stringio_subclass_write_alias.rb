# A write that calls an alias of StringIO's own write writes the bytes once.
require "stringio"
class W < StringIO
  alias raw_write write
  def write(s) = raw_write(s)
end
w = W.new
w << "c"
w.puts "d"
w.print "e"
p w.string
