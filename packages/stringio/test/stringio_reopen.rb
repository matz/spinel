# StringIO#reopen: no argument (an empty read-write String), a String with
# and without a mode (a String or IO::* flags), another StringIO; position,
# line number and the closed sides start over.
require "stringio"

io = StringIO.new(+"example\nsecond")
io.gets
io.close
p io.reopen.equal?(io), io.string, io.pos, io.lineno, io.closed_read?, io.closed_write?

io.reopen("reopened", IO::RDONLY)
p io.string, io.closed_read?, io.closed_write?
io.reopen(+"twice", IO::WRONLY)
p io.string, io.closed_read?, io.closed_write?
io.reopen(+"three", IO::RDWR | IO::APPEND)
io << "!"
p io.string, io.closed_read?, io.closed_write?

io = StringIO.new(+"hello", "a")
io.reopen(+"goodbye")
io << "x"
p io.string
io.reopen(+"goodbye", "a")
io << "x"
p io.string
io.reopen(+"goodbye", "wb")
io << "x"
p io.string
io.reopen("frozen", "r")
p io.read

begin
  io.reopen("burn", IO::WRONLY)
rescue SystemCallError => e
  puts e.class
end
begin
  io.reopen("burn", IO::RDONLY | IO::TRUNC)
rescue FrozenError => e
  puts e.class
end
begin
  io.reopen(Object.new)
rescue TypeError => e
  puts "TypeError: #{e.message}"
end
begin
  io.reopen(Object.new, "r")
rescue TypeError => e
  puts "TypeError: #{e.message}"
end

orig = StringIO.new(+"Original", "w+")   # (an Integer mode in the constructor is not modelled yet)
orig.write("BLAH")
io.reopen(orig)
p io.string, io.pos

# reopening a StringIO as itself keeps its position and line number
me = StringIO.new(+"a\nb\nc\n")
me.gets
me.reopen(me)
p me.pos, me.lineno, me.gets
# a read-only mode with IO::TRUNC still empties the String
ro = StringIO.new(+"x")
ro.reopen(+"abc", IO::RDONLY | IO::TRUNC)
p ro.string, ro.closed_write?
