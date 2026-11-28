# StringIO#truncate past the end extends the String with NUL bytes, as CRuby
# (and File#truncate) do; a negative length is Errno::EINVAL. The String was
# left as it was, and a negative length was read as 0.
require "stringio"
io = StringIO.new(+"ab")
io.truncate(5)
p io.string
p io.size
io.truncate(1)
p io.string
begin
  io.truncate(-1)
rescue Errno::EINVAL => e
  p e.class
end
io2 = StringIO.new
io2.write("xy")
io2.truncate(4)
p io2.string.bytes
