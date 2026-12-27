# GzipReader#rewind before anything was read leaves the member to be read.
require "zlib"
require "stringio"
def gz(s)
  io = StringIO.new
  w = Zlib::GzipWriter.new(io)
  w.orig_name = "name.txt"
  w.write(s)
  w.close
  io.string
end
one = gz("first\nsecond\n")
r = Zlib::GzipReader.new(StringIO.new(one))
p r.rewind, r.pos, r.orig_name
p r.read
r.rewind
p r.gets, r.lineno
r = Zlib::GzipReader.new(StringIO.new(one))
r.rewind
r.rewind
p r.gets, r.read, r.eof?
# a member that starts part of the way into its IO, with another behind it
io = StringIO.new("skip" + one + gz("next\n"))
io.pos = 4
r = Zlib::GzipReader.new(io)
r.rewind
p io.pos
p r.read
rest = r.unused
p rest.bytesize
p Zlib::GzipReader.new(StringIO.new(rest)).read
io = StringIO.new("skip" + one)
io.pos = 4
r = Zlib::GzipReader.new(io)
r.read
r.rewind
p io.pos, r.read
