# StringIO#seek(offset) with a negative offset and no whence raises
# Errno::EINVAL, as seek(offset, IO::SEEK_SET) does.
require "stringio"
io = StringIO.new("abc")
begin
  p io.seek(-1)
rescue Errno::EINVAL => e
  p e.class
end
begin
  p io.seek(-1, IO::SEEK_SET)
rescue Errno::EINVAL => e
  p e.class
end
p io.seek(2), io.read, io.seek(0), io.read(1), io.pos
