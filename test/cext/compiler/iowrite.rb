require_relative "iowrite"
require "stringio"
class Appendable
  attr_reader :last
  def write(value)
    @last = value
    :written
  end
end
sink = Appendable.new
p WriteValue.write(sink, 123)
p sink.last
p WriteValue.append(sink, :hello).equal?(sink)
p sink.last
p (sink << "text").equal?(sink)
p sink.last
r, w = IO.pipe
p WriteValue.write(w, "a\0b")
p WriteValue.append(w, "é").equal?(w)
w.close
p r.read.bytes
r.close
begin
  WriteValue.write(w, "closed")
rescue IOError => e
  p e.message
end
buffer = StringIO.new
p WriteValue.write(buffer, "abc")
p WriteValue.append(buffer, "def").equal?(buffer)
p buffer.string
