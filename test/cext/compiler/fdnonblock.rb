require_relative "fdnonblock"

reader, writer = IO.pipe
[reader, writer].each do |io|
  flags = io.fcntl(FdNonblock.get)
  io.fcntl(FdNonblock.set, flags & ~FdNonblock.flag)
  p io.fcntl(FdNonblock.get) & FdNonblock.flag
  2.times do
    FdNonblock.enable(io.fileno)
    p io.fcntl(FdNonblock.get) == (flags | FdNonblock.flag)
  end
  io.close
end
begin
  FdNonblock.enable(-1)
rescue SystemCallError => e
  p e.class
end

# stdout on a pipe: the output held in the buffer comes first, and a full pipe loses none
reader, writer = IO.pipe
shown = STDOUT.dup
STDOUT.flush
STDOUT.reopen(writer)
writer.close
print "held"
FdNonblock.enable(STDOUT.fileno)
taken = Thread.new { sleep 0.1; reader.read }
3000.times { |i| print i.to_s.rjust(50, ".") }
STDOUT.flush
STDOUT.reopen(shown)
text = taken.value
p text.size, text.start_with?("held" + "0".rjust(50, ".")), text.end_with?("2999")
p (0...3000).all? { |i| text[4 + i * 50, 50] == i.to_s.rjust(50, ".") }
