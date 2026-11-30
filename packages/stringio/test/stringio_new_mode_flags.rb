# StringIO.new / .open with IO::* flags (the access mode, IO::TRUNC,
# IO::APPEND), or a mode known only at run time (a String, flags or nil),
# as CRuby's; these were refused (sp_StringIO_new_sm took a String alone).
# Opened to append ("a", "a+", IO::APPEND), the position starts at 0 and
# each write goes to the end, as CRuby's.
require "stringio"
# (the flags' values are the host's O_* bits: printed by name, not number)
{ RDONLY: IO::RDONLY, RDWR: IO::RDWR, WRONLY: IO::WRONLY, WRONLY_TRUNC: IO::WRONLY | IO::TRUNC,
  RDWR_APPEND: IO::RDWR | IO::APPEND }.each do |name, m|
  io = StringIO.open(+"example", m)
  p [name, io.closed_read?, io.closed_write?, io.string, io.pos]
end
io = StringIO.new(+"abc", IO::RDWR | IO::APPEND)
io.write("d")
p io.string
io = StringIO.new(+"Original", IO::RDWR | IO::TRUNC)
io.write("BLAH")
p io.string
begin
  StringIO.open("example".freeze, IO::TRUNC)
rescue => e
  p e.class
end
begin
  StringIO.new("lit".freeze, IO::RDWR)
rescue SystemCallError => e
  p e.class
end
p StringIO.new("ro".freeze, IO::RDONLY).read
modes = ["r", IO::WRONLY, nil]
modes.each do |m|
  io = StringIO.new(+"xy", m)
  p [io.closed_read?, io.closed_write?]
end
begin
  StringIO.new(+"xy", [1, :r].last)
rescue TypeError => e
  p e.message
end
class Buf < StringIO
  def initialize(s, m)
    super(s, m)
    @tag = :buf
  end
  attr_reader :tag
end
b = Buf.new(+"sub", IO::WRONLY | IO::APPEND)
b.write("!")
p [b.string, b.closed_read?, b.tag]
io = StringIO.new(+"head", "a+")
p io.pos, io.read(2)
io.write("X")
p io.pos, io.string
io.pos = 1
io.print("Y")
io.puts("z")
p io.pos, io.string
io.rewind
p io.read
io = StringIO.new(+"q", "a")
io << "r" << "s"
io.putc "t"
p io.string, io.pos
io.reopen(+"ab", "a")
p io.pos
io.write("c")
p io.string
