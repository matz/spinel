require_relative "ioprint"

class PrintSink
  attr_reader :got
  def initialize = @got = []
  def write(value) = @got << value
end

sink = PrintSink.new
p sink.print("a", 1, nil)
p PrintValues.send_to(sink, :b, false)
p sink.got

reader, writer = IO.pipe
$\ = "!"
PrintValues.send_to(writer, "a\0b", "é")
$\ = nil
writer.close
p reader.read.bytes
reader.close
begin
  PrintValues.send_to(writer, "closed")
rescue IOError => e
  p e.class
end
