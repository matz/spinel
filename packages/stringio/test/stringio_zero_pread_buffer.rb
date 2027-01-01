require "stringio"

# A zero-length positional read returns the supplied buffer unchanged.
io = StringIO.new("abc")
io.pos = 1
buf = +"é"
p io.pread(0, 0, buf).equal?(buf)
p [buf, buf.encoding.name, io.pos]
frozen_buf = "kept".freeze
p io.pread(0, -1, frozen_buf).equal?(frozen_buf)
p [io.pread(0, 99, nil), io.pread(0, 0).encoding.name]
begin
  io.pread(1, -1, buf)
rescue Errno::EINVAL
  p :invalid_offset
end
