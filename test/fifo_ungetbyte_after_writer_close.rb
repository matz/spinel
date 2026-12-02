# A byte pushed back with ungetbyte after readpartial raised EOFError at the
# writer's close comes before the bytes a later writer sends.
require "tmpdir"
fifo = File.join(Dir.tmpdir, "sp_fifo_ungetbyte_#{Process.pid}")
File.mkfifo(fifo)
at_end = Queue.new
sent = Queue.new
reader = Thread.new do
  File.open(fifo, "r") do |io|
    data = [io.readpartial(8), (io.readpartial(8) rescue $!.class)]
    at_end << 1
    sent.pop
    io.ungetbyte(97)
    [data, io.getc, io.getc, io.read]
  end
end
writer = Thread.new do
  File.open(fifo, "w") { |io| io.write("x") }
  at_end.pop
  File.open(fifo, "w") { |io| io.write("b") }
  sent << 1
end
p reader.join(5)&.value
p writer.join(5) ? :writer_done : :writer_stuck
File.delete(fifo)
