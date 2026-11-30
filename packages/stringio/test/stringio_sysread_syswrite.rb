# StringIO#sysread / #readpartial without a length, or a nil one, read the
# rest ("" at the end), as read does; a length that is not an Integer (nor
# #to_int one) raises TypeError. #syswrite is write of one argument.
require "stringio"
io = StringIO.new(+"example")
p io.sysread
io.pos = 3
p io.sysread, io.pos
p io.sysread
io = StringIO.new("example")
p io.sysread(nil), io.pos
io.pos = 4
p io.sysread(nil)
p StringIO.new("abc").readpartial(nil, +"zz")
p StringIO.new("abc").read_nonblock(nil)
begin
  StringIO.new("example").sysread(Object.new)
rescue TypeError => e
  p e.message
end
o = Object.new
def o.to_int = 2
p StringIO.new("example").sysread(o)
begin
  StringIO.new(+"test", "w").sysread
rescue IOError => e
  p e.message
end
io = StringIO.new(+"12345")
io.pos = 2
p io.syswrite("x"), io.string
p io.syswrite(7), io.string
io.pos = 8
io.syswrite("x")
p io.string
p io.syswrite(""), io.syswrite(nil)
io = StringIO.new(+"example", "a")
io.syswrite(", just testing")
p io.string
begin
  StringIO.new(+"test", "r").syswrite("t")
rescue IOError => e
  p e.message
end
io = StringIO.new(+"test")
io.close_write
begin
  io.syswrite("t")
rescue IOError => e
  p e.message
end
