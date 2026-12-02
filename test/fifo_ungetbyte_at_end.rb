# A byte pushed back with ungetbyte after readpartial raised EOFError at the
# writer's close is read once, and the next reads answer the end.
require "tmpdir"
fifo = File.join(Dir.tmpdir, "sp_fifo_ungetbyte_end_#{Process.pid}")
File.mkfifo(fifo)
reader = Thread.new do
  File.open(fifo, "r") do |io|
    data = [io.readpartial(8), (io.readpartial(8) rescue $!.class)]
    io.ungetbyte(97)
    [data, io.getc, io.getc, io.eof?, io.read]
  end
end
writer = Thread.new { File.open(fifo, "w") { |io| io.write("x") } }
p reader.join(5)&.value
p writer.join(5) ? :writer_done : :writer_stuck
File.delete(fifo)
