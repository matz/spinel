# StringIO#ungetc/#ungetbyte (CRuby's strio_unget_bytes), close_read/close_write and
# their predicates, lineno=, printf, each_codepoint, binmode, sync=, the
# encoding readers, set_encoding_by_bom (UTF-8 BOM) and write_nonblock.
require "stringio"

io = StringIO.new(+"hello")
io.getc; io.getc
io.ungetc("XY")
p io.string, io.pos
io.ungetc("123")              # more than pos: pushes the rest right
p io.string, io.pos, io.read
io = StringIO.new(+"ab")
io.read
io.ungetc("xyz")
p io.string, io.pos
io = StringIO.new(+"abc")
io.pos = 5
io.ungetc("Z")
p io.string, io.pos
io = StringIO.new(+"abc")
io.ungetc(0x263A)             # a codepoint
p io.string
io = StringIO.new(+"abc")
io.getc
io.ungetbyte(0x41)
p io.string, io.read
p StringIO.new(+"q").ungetc(nil)

io = StringIO.new(+"ab", "r")
p io.closed_read?, io.closed_write?, io.closed?
io.close_read
p io.closed_read?, io.closed?
begin
  io.close_write
rescue IOError => e
  puts "IOError: #{e.message}"
end
io = StringIO.new(+"ab")
io.close_write
p io.closed_write?, io.closed?, io.read
begin
  io.write("x")
rescue IOError => e
  puts "IOError: #{e.message}"
end

io = StringIO.new(+"a\nb\nc\n")
io.lineno = 10
io.gets
p io.lineno

out = StringIO.new
out.printf("%05d|%-3s|%.2f\n", 42, "ab", 3.14159)
p out.string
cps = []
StringIO.new(+"añb").each_codepoint { |c| cps << c }
p cps
p StringIO.new(+"x").binmode.class
p StringIO.new(+"x").external_encoding, StringIO.new(+"x".b).external_encoding
p StringIO.new(+"x").internal_encoding
io = StringIO.new(+"\xEF\xBB\xBFhi")
p io.set_encoding_by_bom, io.read
p StringIO.new(+"hi").set_encoding_by_bom
s = StringIO.new
p s.write_nonblock("abc"), s.string
p (s.sync = false)

# binmode / set_encoding: the StringIO's encoding, and its String's when it
# can write it (a frozen one keeps its own)
io = StringIO.new(+"abc")
p io.binmode.equal?(io), io.external_encoding, io.string.encoding
p io.read.encoding
io = StringIO.new("abc".b)
io.set_encoding("UTF-8")
p io.external_encoding, io.string.encoding, io.read.encoding
io.set_encoding(Encoding::BINARY)
p io.external_encoding, io.string.encoding
io = StringIO.new("frozen")
io.binmode
p io.external_encoding, io.string.encoding
p StringIO.new(+"q").set_encoding(nil).external_encoding
begin
  StringIO.new(+"x").ungetc(Object.new)
rescue TypeError => e
  puts "TypeError: #{e.message}"
end
io = StringIO.new(+"b".b)
io.ungetc(0x41)
p io.string, io.string.encoding
io = StringIO.new("\xEF\xBB\xBFab".b)
p io.set_encoding_by_bom, io.external_encoding, io.string.encoding, io.read
p StringIO.new("\xEF\xBB\xBF".b, "w").set_encoding_by_bom
