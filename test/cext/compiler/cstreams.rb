require_relative "cstreams"
require "stringio"
original = CStreams.streams
p original == [STDIN, STDOUT, STDERR]
reader, writer = IO.pipe
begin
  $stdin = reader
  $stdout = writer
  $stderr = writer
  changed = CStreams.streams
ensure
  $stdin = STDIN
  $stdout = STDOUT
  $stderr = STDERR
end
p changed == [reader, writer, writer]
p CStreams.streams == original
reader.close
writer.close

buffer = StringIO.new
begin
  $stdout = buffer
  redirected = CStreams.streams
ensure
  $stdout = STDOUT
end
p redirected == [STDIN, buffer, STDERR]
