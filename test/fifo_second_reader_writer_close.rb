# Two handles read one FIFO. One handle reads the writer's bytes up to the
# writer's close, then the other handle reads: read returns "" and gets nil.
# On macOS select(2) stops returning the FIFO readable once a read(2) on any
# handle has returned 0, so the second handle waited on.
require "tmpdir"
fifo = File.join(Dir.tmpdir, "sp_fifo_second_reader_#{Process.pid}")
File.mkfifo(fifo)
opened = Queue.new
closed = Queue.new
first_done = Queue.new
first = Thread.new do
  File.open(fifo, "r") do |io|
    opened << 1
    closed.pop
    io.read.tap { first_done << 1 }
  end
end
second = Thread.new do
  File.open(fifo, "r") do |io|
    opened << 1
    first_done.pop
    [io.read, io.gets, io.eof?]
  end
end
writer = Thread.new do
  File.open(fifo, "w") do |io|
    io.write("ab")
    io.flush
    2.times { opened.pop }
  end
  closed << 1
end
p first.join(5)&.value
p second.join(5)&.value
p writer.join(5) ? :writer_done : :writer_stuck
File.delete(fifo)
